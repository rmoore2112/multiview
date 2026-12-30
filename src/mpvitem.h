#pragma once

#include <QQuickFramebufferObject>
#include <QTimer>
#include <memory>

struct mpv_handle;
struct mpv_event;
struct mpv_node;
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
    // A video, unlike a live stream, has a place in it, an end, and can pause.
    // Set these before the source.
    Q_PROPERTY(bool live MEMBER m_live)
    // Seconds to save up before playing, for channels that arrive in bursts.
    Q_PROPERTY(int reserve MEMBER m_reserve)
    Q_PROPERTY(double startAt MEMBER m_position)
    Q_PROPERTY(int audioTrack MEMBER m_audioTrack)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(bool buffering READ buffering NOTIFY bufferingChanged)
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)
    Q_PROPERTY(QString videoFormat READ videoFormat NOTIFY videoFormatChanged)

public:
    enum Status { Idle, Loading, Playing, Failed, Finished };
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

    double position() const { return m_position; }
    double duration() const { return m_duration; }
    bool buffering() const { return m_buffering; }
    bool paused() const { return m_paused; }
    void setPaused(bool paused);

    Q_INVOKABLE void reload();
    Q_INVOKABLE void seek(double position);

signals:
    void sourceChanged();
    void mutedChanged();
    void volumeChanged();
    void statusChanged();
    void videoFormatChanged();
    void positionChanged();
    void durationChanged();
    void pausedChanged();
    void bufferingChanged();

private slots:
    void processEvents();

private:
    void handleEvent(mpv_event *event);
    void setStatus(Status status, const QString &error = {});
    void askPosition();
    void takeLargestPicture(const mpv_node &tracks);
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
    bool m_live = true, m_paused = false, m_buffering = false;
    int m_reserve = 0;
    int m_audioTrack = 0;
    double m_position = 0, m_duration = 0;
    // Tells answers about this source and place from late ones about another.
    quint64 m_asked = 1;
    QTimer m_clock;
};
