#pragma once

#include <QJsonObject>
#include <QObject>
#include <QTimer>
#include <QVariantList>

#include <functional>

#include "backend.h"

class QNetworkAccessManager;
class QNetworkReply;

// The Multiview server that builds the TV's grid. The app takes its channels,
// logos, saved grids and Jellyfin library from it, plays them here, and can
// hand the grid on screen to the TV.
class Server : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString address READ address NOTIFY addressChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY stateChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(bool jellyfin READ jellyfin NOTIFY stateChanged)
    // How many tiles the TV can show.
    Q_PROPERTY(int maxTiles READ maxTiles NOTIFY stateChanged)
    // In the shape of an HDHomeRun's channels, plus "id" and "logo".
    Q_PROPERTY(QVariantList channels READ channels NOTIFY channelsChanged)
    // Grids saved on the server, in the shape of the Backend's presets.
    Q_PROPERTY(QVariantList presets READ presets NOTIFY presetsChanged)
    // What browse() found; the first entry of each section carries "heading".
    Q_PROPERTY(QVariantList library READ library NOTIFY libraryChanged)
    Q_PROPERTY(bool libraryLoading READ libraryLoading NOTIFY libraryChanged)
    Q_PROPERTY(QString libraryError READ libraryError NOTIFY libraryChanged)
    Q_PROPERTY(bool sending READ sending NOTIFY sendingChanged)

public:
    explicit Server(QObject *parent = nullptr);

    QString address() const { return m_address; }
    // An empty address means there is no server.
    void setAddress(const QString &address);
    bool connected() const { return m_connected; }
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }
    bool jellyfin() const { return m_connected && m_jellyfin; }
    int maxTiles() const { return m_maxTiles; }
    QVariantList channels() const { return m_channels; }
    QVariantList presets() const { return m_presets; }
    QVariantList library() const { return m_library; }
    bool libraryLoading() const { return m_libraryLoading; }
    QString libraryError() const { return m_libraryError; }
    bool sending() const { return m_sending; }

    // Loads the state and the channel list.
    Q_INVOKABLE void refresh();
    // The front page of the library, a folder, or the results of a search.
    Q_INVOKABLE void browse(const QString &folder, const QString &search);
    // Asks where a video was left; answers with itemFound or itemFailed.
    Q_INVOKABLE void lookup(const QString &id);
    // Keeps the place in a video.
    Q_INVOKABLE void savePlace(const QString &id, double position);

    // Puts these tiles on the TV. Answers with sent or failed. Places are the
    // positions of the videos among them, by id.
    Q_INVOKABLE void send(const QVariantList &tiles, int audio, const QVariantMap &places);
    // Why the TV can't show these tiles, or nothing.
    Q_INVOKABLE QString whyNot(const QVariantList &tiles) const;

    Q_INVOKABLE void savePreset(const QString &name, const QVariantList &tiles);
    Q_INVOKABLE void deletePreset(const QString &name);
    Q_INVOKABLE bool hasPreset(const QString &name) const;
    Q_INVOKABLE QVariantList presetTiles(const QString &name) const;

    Q_INVOKABLE QString playUrl(const QString &id) const;
    // The channel's logo as the TV shows it; empty when it has none.
    Q_INVOKABLE QString logoUrl(const QString &id) const;
    Q_INVOKABLE QString artUrl(const QString &art) const;

    // The same tile played through the server, when the server has it. Two
    // screens on one antenna channel then share a tuner.
    Tile adopt(const Tile &tile) const;

    static QString baseUrl(const QString &address);
    // The server's id for a channel that was added by its own address.
    static QString idFromUrl(const QString &url);
    static QVariantList parseChannels(const QByteArray &json, const QString &base);
    static QVariantList parseLibrary(const QByteArray &json);

signals:
    void addressChanged();
    void stateChanged();
    void channelsChanged();
    void presetsChanged();
    void libraryChanged();
    void sendingChanged();
    void itemFound(const QString &id, const QVariantMap &item);
    void itemFailed(const QString &id, const QString &error);
    void sent(bool playerOnline);
    void failed(const QString &error);

private:
    using Done = std::function<void(const QByteArray &body, const QString &error)>;
    void get(const QString &path, const Done &done);
    void act(const QJsonObject &action, const Done &done);
    void finish(QNetworkReply *reply, const Done &done);
    void poll(bool channelsToo);
    void readState(const QByteArray &json);
    void setState(bool connected, bool loading, const QString &error);
    void sendNext(QList<QJsonObject> actions);
    void setSending(bool sending);

    QNetworkAccessManager *m_network;
    QString m_address, m_base;
    int m_generation = 0;
    bool m_connected = false, m_loading = false, m_jellyfin = false, m_player = false, m_sending = false;
    QString m_error;
    int m_maxTiles = 4;
    QVariantList m_channels, m_presets;
    QVariantList m_library;
    bool m_libraryLoading = false;
    QString m_libraryError;
    int m_browse = 0;
    QTimer m_poll;
};
