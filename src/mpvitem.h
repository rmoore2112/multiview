#pragma once

#include <QQuickFramebufferObject>
#include <QTimer>
#include <memory>

struct mpv_handle;
struct mpv_event;
struct MpvUpdateBridge;

// One live stream, decoded by libmpv and drawn into the Qt Quick scene.
// libmpv rather than Qt Multimedia because broadcast TV is mostly interlaced
// MPEG-2, which needs deinterlacing, and hardware decoding on small GPUs.
class MpvItem : public QQuickFramebufferObject {
    Q_OBJECT
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY mutedChanged)
    Q_PROPERTY(int volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY statusChanged)
    Q_PROPERTY(QString videoFormat READ videoFormat NOTIFY videoFormatChanged)

public:
    enum Status { Idle, Loading, Playing, Failed };
    Q_ENUM(Status)

    explicit MpvItem(QQuickItem *parent = nullptr);
    ~MpvItem() override;

    Renderer *createRenderer() const override;

    QString source() const { return m_source; }
    void setSource(const QString &source);
    bool muted() const { return m_muted; }
    void setMuted(bool muted);
    int volume() const { return m_volume; }
    void setVolume(int volume);
    Status status() const { return m_status; }
    QString errorString() const { return m_error; }
    QString videoFormat() const;

    Q_INVOKABLE void reload();

signals:
    void sourceChanged();
    void mutedChanged();
    void volumeChanged();
    void statusChanged();
    void videoFormatChanged();

private slots:
    void processEvents();

private:
    void handleEvent(mpv_event *event);
    void setStatus(Status status, const QString &error = {});
    void failAndRetry(const QString &error);

    mpv_handle *m_mpv = nullptr;
    std::shared_ptr<MpvUpdateBridge> m_bridge;
    QString m_source;
    bool m_muted = false;
    int m_volume = 100;
    Status m_status = Idle;
    QString m_error;
    QString m_lastLog;
    QString m_codec;
    qint64 m_height = 0;
    QTimer m_retry;
};
