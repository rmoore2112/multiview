#pragma once

#include <QObject>
#include <QUrl>
#include <QVariantList>

class QNetworkAccessManager;

// An M3U playlist of channels from an IPTV server, such as Dispatcharr's
// /output/m3u. Channels have the same shape as an HDHomeRun's.
class Playlist : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList channels READ channels NOTIFY channelsChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit Playlist(QObject *parent = nullptr);

    QString url() const { return m_url; }
    // Loads the playlist at url; an empty one clears the channels.
    void setUrl(const QString &url);
    QVariantList channels() const { return m_channels; }
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE QVariantMap adjacentChannel(const QString &url, int step) const;

    // Relative stream URLs are resolved against base.
    static QVariantList parse(const QByteArray &m3u, const QUrl &base = {}, QString *error = nullptr);

signals:
    void channelsChanged();
    void loadingChanged();
    void errorChanged();

private:
    void setChannels(const QVariantList &channels);
    void finish(const QString &error);
    void setLoading(bool loading);

    QNetworkAccessManager *m_network;
    QString m_url;
    QVariantList m_channels;
    bool m_loading = false;
    QString m_error;
    int m_generation = 0;
};
