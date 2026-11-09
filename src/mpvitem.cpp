// The render-API wiring follows mpv-examples (libmpv/qml), which is public
// domain.
#include "mpvitem.h"

#include <QGuiApplication>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QQuickOpenGLUtils>
#include <QtGui/qguiapplication_platform.h>

#include <mpv/client.h>
#include <mpv/render_gl.h>

#include <mutex>

// mpv calls back from its own threads. The bridge outlives the item (the
// renderer holds a reference) and forgets the item when it is destroyed, so a
// late callback never touches a deleted object.
struct MpvUpdateBridge {
    std::mutex mutex;
    MpvItem *item = nullptr;

    void requestUpdate() {
        std::lock_guard lock(mutex);
        if (item)
            QMetaObject::invokeMethod(item, "update", Qt::QueuedConnection);
    }
};

namespace {

void *getProcAddress(void *, const char *name) {
    QOpenGLContext *context = QOpenGLContext::currentContext();
    return context ? reinterpret_cast<void *>(context->getProcAddress(name)) : nullptr;
}

void onRenderUpdate(void *bridge) {
    static_cast<MpvUpdateBridge *>(bridge)->requestUpdate();
}

void onWakeup(void *item) {
    QMetaObject::invokeMethod(static_cast<MpvItem *>(item), "processEvents", Qt::QueuedConnection);
}

QString friendlyCodec(const QString &codec) {
    if (codec == "mpeg2video") return "MPEG-2";
    if (codec == "hevc") return "HEVC";
    if (codec == "h264") return "H.264";
    if (codec == "av1") return "AV1";
    return codec.toUpper();
}

class MpvRenderer : public QQuickFramebufferObject::Renderer {
public:
    // The renderer keeps its own client handle, so the mpv core lives until
    // the render context is freed here on the render thread, even when the
    // item is destroyed first.
    MpvRenderer(mpv_handle *mpv, std::shared_ptr<MpvUpdateBridge> bridge)
        : m_mpv(mpv), m_bridge(std::move(bridge)) {}

    ~MpvRenderer() override {
        if (m_context)
            mpv_render_context_free(m_context);
        if (m_mpv)
            mpv_destroy(m_mpv);
    }

    QOpenGLFramebufferObject *createFramebufferObject(const QSize &size) override {
        if (!m_context && m_mpv) {
            mpv_opengl_init_params gl{getProcAddress, nullptr};
            // VA-API decoding hands frames to OpenGL through the Wayland
            // display, so mpv needs it to keep decoding on the GPU.
            void *wayland = nullptr;
            if (auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>())
                wayland = app->display();
            mpv_render_param params[] = {
                {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
                {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl},
                {wayland ? MPV_RENDER_PARAM_WL_DISPLAY : MPV_RENDER_PARAM_INVALID, wayland},
                {MPV_RENDER_PARAM_INVALID, nullptr},
            };
            if (mpv_render_context_create(&m_context, m_mpv, params) >= 0)
                mpv_render_context_set_update_callback(m_context, onRenderUpdate, m_bridge.get());
            else
                m_context = nullptr;
        }
        return new QOpenGLFramebufferObject(size);
    }

    void render() override {
        if (!m_context)
            return;
        mpv_render_context_update(m_context);
        QOpenGLFramebufferObject *fbo = framebufferObject();
        mpv_opengl_fbo target{static_cast<int>(fbo->handle()), fbo->width(), fbo->height(), 0};
        int flip = 0;
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_OPENGL_FBO, &target},
            {MPV_RENDER_PARAM_FLIP_Y, &flip},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        mpv_render_context_render(m_context, params);
        QQuickOpenGLUtils::resetOpenGLState();
    }

private:
    mpv_handle *m_mpv;
    mpv_render_context *m_context = nullptr;
    std::shared_ptr<MpvUpdateBridge> m_bridge;
};

} // namespace

MpvItem::MpvItem(QQuickItem *parent)
    : QQuickFramebufferObject(parent), m_bridge(std::make_shared<MpvUpdateBridge>()) {
    m_bridge->item = this;

    m_retry.setSingleShot(true);
    m_retry.setInterval(5000);
    connect(&m_retry, &QTimer::timeout, this, &MpvItem::reload);

    m_mpv = mpv_create();
    if (!m_mpv) {
        setStatus(Failed, tr("mpv could not start"));
        return;
    }

    auto option = [this](const char *name, const char *value) { mpv_set_option_string(m_mpv, name, value); };
    option("vo", "libmpv");
    option("hwdec", "auto-safe");
    option("deinterlace", "auto");
    // Several streams share one GPU, so trade scaling quality for headroom.
    option("profile", "fast");
    option("config", "no");
    option("load-scripts", "no");
    option("ytdl", "no");
    option("osc", "no");
    option("input-default-bindings", "no");
    option("input-vo-keyboard", "no");
    option("idle", "yes");
    option("audio-client-name", "multiview");
    option("network-timeout", "15");
    // Subtitles and forced captions crowd a small tile, so tiles start without them.
    option("sid", "no");

    mpv_request_log_messages(m_mpv, "error");
    mpv_observe_property(m_mpv, 0, "video-format", MPV_FORMAT_STRING);
    mpv_observe_property(m_mpv, 0, "height", MPV_FORMAT_INT64);
    mpv_set_wakeup_callback(m_mpv, onWakeup, this);

    if (mpv_initialize(m_mpv) < 0) {
        mpv_destroy(m_mpv);
        m_mpv = nullptr;
        setStatus(Failed, tr("mpv could not start"));
    }
}

MpvItem::~MpvItem() {
    {
        std::lock_guard lock(m_bridge->mutex);
        m_bridge->item = nullptr;
    }
    if (m_mpv) {
        mpv_set_wakeup_callback(m_mpv, nullptr, nullptr);
        // The core may outlive this handle until the renderer lets go, so stop
        // playback now rather than leaving a stream's audio running.
        const char *stop[] = {"stop", nullptr};
        mpv_command(m_mpv, stop);
        mpv_destroy(m_mpv);
    }
}

QQuickFramebufferObject::Renderer *MpvItem::createRenderer() const {
    return new MpvRenderer(m_mpv ? mpv_create_client(m_mpv, nullptr) : nullptr, m_bridge);
}

void MpvItem::setSource(const QString &source) {
    if (source == m_source)
        return;
    m_source = source;
    emit sourceChanged();
    reload();
}

void MpvItem::reload() {
    m_retry.stop();
    if (!m_mpv)
        return;
    if (m_source.isEmpty()) {
        const char *stop[] = {"stop", nullptr};
        mpv_command_async(m_mpv, 0, stop);
        setStatus(Idle);
        return;
    }
    const QByteArray url = m_source.toUtf8();
    const char *load[] = {"loadfile", url.constData(), "replace", nullptr};
    mpv_command_async(m_mpv, 0, load);
    setStatus(Loading);
}

void MpvItem::setMuted(bool muted) {
    if (muted == m_muted)
        return;
    m_muted = muted;
    if (m_mpv) {
        int flag = muted;
        mpv_set_property_async(m_mpv, 0, "mute", MPV_FORMAT_FLAG, &flag);
    }
    emit mutedChanged();
}

void MpvItem::setVolume(int volume) {
    volume = qBound(0, volume, 130);
    if (volume == m_volume)
        return;
    m_volume = volume;
    if (m_mpv) {
        double value = volume;
        mpv_set_property_async(m_mpv, 0, "volume", MPV_FORMAT_DOUBLE, &value);
    }
    emit volumeChanged();
}

QString MpvItem::videoFormat() const {
    if (m_codec.isEmpty())
        return {};
    return m_height > 0 ? QStringLiteral("%1 · %2").arg(m_height).arg(friendlyCodec(m_codec)) : friendlyCodec(m_codec);
}

void MpvItem::processEvents() {
    while (m_mpv) {
        mpv_event *event = mpv_wait_event(m_mpv, 0);
        if (event->event_id == MPV_EVENT_NONE)
            break;
        handleEvent(event);
    }
}

void MpvItem::handleEvent(mpv_event *event) {
    switch (event->event_id) {
    case MPV_EVENT_LOG_MESSAGE: {
        // mpv's error codes are generic ("loading failed"), so keep the last
        // error line, which carries the HTTP status or network reason.
        auto *message = static_cast<mpv_event_log_message *>(event->data);
        m_lastLog = QString::fromUtf8(message->text).trimmed();
        break;
    }
    case MPV_EVENT_START_FILE:
        m_lastLog.clear();
        setStatus(Loading);
        break;
    case MPV_EVENT_PLAYBACK_RESTART:
        setStatus(Playing);
        break;
    case MPV_EVENT_END_FILE: {
        auto *end = static_cast<mpv_event_end_file *>(event->data);
        if (end->reason == MPV_END_FILE_REASON_ERROR)
            failAndRetry(m_lastLog.isEmpty() ? QString::fromUtf8(mpv_error_string(end->error)) : m_lastLog);
        else if (end->reason == MPV_END_FILE_REASON_EOF)
            // A live stream never ends on purpose; a dropped connection does.
            failAndRetry(tr("The stream stopped"));
        break;
    }
    case MPV_EVENT_PROPERTY_CHANGE: {
        auto *property = static_cast<mpv_event_property *>(event->data);
        const QByteArray name = property->name;
        if (name == "video-format") {
            m_codec = property->format == MPV_FORMAT_STRING ? QString::fromUtf8(*static_cast<char **>(property->data)) : QString();
            emit videoFormatChanged();
        } else if (name == "height") {
            m_height = property->format == MPV_FORMAT_INT64 ? *static_cast<int64_t *>(property->data) : 0;
            emit videoFormatChanged();
        }
        break;
    }
    default:
        break;
    }
}

void MpvItem::failAndRetry(const QString &error) {
    setStatus(Failed, error);
    if (!m_source.isEmpty())
        m_retry.start();
}

void MpvItem::setStatus(Status status, const QString &error) {
    if (status == m_status && error == m_error)
        return;
    m_status = status;
    m_error = error;
    emit statusChanged();
}
