#include "playlist.h"

#include "hdhomerun.h"

#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>

Playlist::Playlist(QObject *parent) : QObject(parent), m_network(new QNetworkAccessManager(this)) {}

void Playlist::setUrl(const QString &url) {
    const QString value = url.trimmed();
    if (value == m_url)
        return;
    m_url = value;
    // The old playlist's channels don't belong to the new address.
    setChannels({});
    refresh();
}

void Playlist::refresh() {
    const int generation = ++m_generation;
    if (m_url.isEmpty()) {
        finish({});
        return;
    }
    setLoading(true);
    QNetworkRequest request{QUrl::fromUserInput(m_url)};
    // Servers with many channels can take a while to write the playlist.
    request.setTransferTimeout(20000);
    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation] {
        reply->deleteLater();
        // A reply for a playlist the user has since changed is stale.
        if (generation != m_generation)
            return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 401 || status == 403) {
            finish(tr("The playlist server refused access (HTTP %1)").arg(status));
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            finish(tr("Couldn't load the playlist: %1").arg(reply->errorString()));
            return;
        }
        QString error;
        const QVariantList channels = parse(reply->readAll(), reply->url(), &error);
        if (error.isEmpty())
            setChannels(channels);
        finish(error);
    });
}

QVariantMap Playlist::adjacentChannel(const QString &url, int step) const {
    return HdHomeRun::adjacentIn(m_channels, url, step);
}

QVariantList Playlist::parse(const QByteArray &m3u, const QUrl &base, QString *error) {
    QString text = QString::fromUtf8(m3u);
    if (text.startsWith(QChar(0xFEFF)))
        text.remove(0, 1);
    // An HLS stream is an M3U too, but its entries are pieces of video.
    if (!text.trimmed().startsWith("#EXTM3U") || text.contains("\n#EXT-X-")) {
        if (error)
            *error = tr("That address isn't an M3U channel playlist");
        return {};
    }

    static const QRegularExpression attribute(R"re(([\w-]+)="([^"]*)")re");
    QVariantList channels;
    QMap<QString, QString> attributes;
    QString name;
    for (const QString &raw : text.split('\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith("#EXTINF:")) {
            attributes.clear();
            qsizetype end = 0;
            for (auto it = attribute.globalMatch(line); it.hasNext();) {
                const QRegularExpressionMatch match = it.next();
                attributes.insert(match.captured(1).toLower(), match.captured(2));
                end = match.capturedEnd();
            }
            // The name follows the first comma after the attributes, whose
            // values can hold commas of their own.
            const qsizetype comma = line.indexOf(',', end);
            name = comma < 0 ? QString() : line.mid(comma + 1).trimmed();
            continue;
        }
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        const QUrl stream = base.isValid() ? base.resolved(QUrl(line)) : QUrl(line);
        if (name.isEmpty())
            name = attributes.value("tvg-name");
        if (name.isEmpty())
            name = stream.fileName().isEmpty() ? stream.host() : stream.fileName();
        channels.append(QVariantMap{
            {"number", attributes.value("tvg-chno", attributes.value("channel-number"))},
            {"name", name},
            {"url", stream.toString(QUrl::FullyEncoded)},
            {"videoCodec", QString()},
            {"audioCodec", QString()},
            {"hd", false},
            {"drm", false},
            {"playable", true},
            {"silent", false},
        });
        attributes.clear();
        name.clear();
    }
    return channels;
}

void Playlist::setChannels(const QVariantList &channels) {
    if (channels == m_channels)
        return;
    m_channels = channels;
    emit channelsChanged();
}

void Playlist::finish(const QString &error) {
    if (error != m_error) {
        m_error = error;
        emit errorChanged();
    }
    setLoading(false);
}

void Playlist::setLoading(bool loading) {
    if (loading == m_loading)
        return;
    m_loading = loading;
    emit loadingChanged();
}
