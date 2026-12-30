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

    m_clock.setInterval(1000);
    connect(&m_clock, &QTimer::timeout, this, &MpvItem::askPosition);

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
    mpv_observe_property(m_mpv, 0, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "track-list", MPV_FORMAT_NODE);
    mpv_observe_property(m_mpv, 0, "paused-for-cache", MPV_FORMAT_FLAG);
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
    setPaused(false);
    emit sourceChanged();
    reload();
}

void MpvItem::reload() {
    m_retry.stop();
    ++m_asked;
    if (!m_mpv)
        return;
    if (m_source.isEmpty()) {
        const char *stop[] = {"stop", nullptr};
        mpv_command_async(m_mpv, 0, stop);
        setStatus(Idle);
        return;
    }
    const QByteArray url = m_source.toUtf8();
    // After a dropped connection a video carries on from where it was.
    QByteArray options;
    if (!m_live) {
        options = "start=" + QByteArray::number(m_position, 'f', 2);
        if (m_audioTrack > 0)
            options += ",aid=" + QByteArray::number(m_audioTrack);
    } else if (m_reserve > 0) {
        options = "cache-pause-initial=yes,cache-pause-wait=" + QByteArray::number(m_reserve);
    }
    const char *load[] = {"loadfile", url.constData(), "replace", "-1", options.constData(), nullptr};
    mpv_command_async(m_mpv, 0, load);
    setStatus(Loading);
}

void MpvItem::setPaused(bool paused) {
    if (paused == m_paused)
        return;
    m_paused = paused;
    if (m_mpv) {
        int flag = paused;
        mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &flag);
    }
    emit pausedChanged();
}

void MpvItem::seek(double position) {
    if (!m_mpv || m_live || m_status != Playing)
        return;
    m_position = qBound(0.0, position, m_duration > 5 ? m_duration - 5 : position);
    ++m_asked;
    const QByteArray target = QByteArray::number(m_position, 'f', 2);
    const char *seek[] = {"seek", target.constData(), "absolute", nullptr};
    mpv_command_async(m_mpv, 0, seek);
    m_clock.start();        // the next look is a full second away
    emit positionChanged();
}

void MpvItem::askPosition() {
    if (m_mpv && !m_live && m_status == Playing)
        mpv_get_property_async(m_mpv, m_asked, "time-pos", MPV_FORMAT_DOUBLE);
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

// Some IPTV channels carry the same picture in several sizes, in any order,
// and mpv takes the first.
void MpvItem::takeLargestPicture(const mpv_node &tracks) {
    if (tracks.format != MPV_FORMAT_NODE_ARRAY)
        return;
    int64_t best = 0, bestArea = 0, selected = 0, selectedArea = 0;
    for (int i = 0; i < tracks.u.list->num; ++i) {
        const mpv_node &track = tracks.u.list->values[i];
        if (track.format != MPV_FORMAT_NODE_MAP)
            continue;
        int64_t id = 0, width = 0, height = 0;
        bool video = false, chosen = false;
        for (int k = 0; k < track.u.list->num; ++k) {
            const QByteArray key = track.u.list->keys[k];
            const mpv_node &value = track.u.list->values[k];
            if (key == "type" && value.format == MPV_FORMAT_STRING)
                video = qstrcmp(value.u.string, "video") == 0;
            else if (key == "selected" && value.format == MPV_FORMAT_FLAG)
                chosen = value.u.flag;
            else if (key == "id" && value.format == MPV_FORMAT_INT64)
                id = value.u.int64;
            else if (key == "demux-w" && value.format == MPV_FORMAT_INT64)
                width = value.u.int64;
            else if (key == "demux-h" && value.format == MPV_FORMAT_INT64)
                height = value.u.int64;
        }
        if (!video)
            continue;
        if (width * height > bestArea) {
            best = id;
            bestArea = width * height;
        }
        if (chosen) {
            selected = id;
            selectedArea = width * height;
        }
    }
    if (selected && best != selected && bestArea > selectedArea)
        mpv_set_property_async(m_mpv, 0, "vid", MPV_FORMAT_INT64, &best);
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
        if (!m_live && !m_clock.isActive())
            m_clock.start();
        break;
    case MPV_EVENT_GET_PROPERTY_REPLY:
        if (event->reply_userdata == m_asked && event->error >= 0 && m_status == Playing) {
            m_position = *static_cast<double *>(static_cast<mpv_event_property *>(event->data)->data);
            emit positionChanged();
        }
        break;
    case MPV_EVENT_END_FILE: {
        auto *end = static_cast<mpv_event_end_file *>(event->data);
        const bool over = end->reason == MPV_END_FILE_REASON_EOF || end->reason == MPV_END_FILE_REASON_ERROR;
        // mpv calls it an error when there was no sound device, so the place
        // tells whether a video ended.
        if (over && !m_live && m_duration > 0 && m_position > m_duration - 30) {
            m_position = m_duration;
            emit positionChanged();
            setStatus(Finished);
        } else if (end->reason == MPV_END_FILE_REASON_ERROR)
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
        } else if (name == "track-list" && m_live && property->format == MPV_FORMAT_NODE) {
            takeLargestPicture(*static_cast<mpv_node *>(property->data));
        } else if (name == "paused-for-cache") {
            m_buffering = property->format == MPV_FORMAT_FLAG && *static_cast<int *>(property->data);
            emit bufferingChanged();
        } else if (name == "duration" && property->format == MPV_FORMAT_DOUBLE) {
            m_duration = *static_cast<double *>(property->data);
            emit durationChanged();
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
    if (status != Playing)
        m_clock.stop();
    m_error = error;
    emit statusChanged();
}
