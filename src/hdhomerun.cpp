#include "hdhomerun.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrl>

HdHomeRun::HdHomeRun(QObject *parent) : QObject(parent), m_network(new QNetworkAccessManager(this)) {
    m_poll.setInterval(5000);
    connect(&m_poll, &QTimer::timeout, this, &HdHomeRun::pollStatus);
}

QString HdHomeRun::normalizeAddress(const QString &address) {
    QString value = address.trimmed();
    if (value.startsWith("http://", Qt::CaseInsensitive))
        value = value.mid(7);
    while (value.endsWith('/'))
        value.chop(1);
    return value;
}

void HdHomeRun::setAddress(const QString &address) {
    const QString value = normalizeAddress(address);
    if (value == m_address)
        return;
    m_address = value;
    emit addressChanged();
    refresh();
}

QNetworkReply *HdHomeRun::get(const QString &url) {
    QNetworkRequest request{QUrl(url)};
    request.setTransferTimeout(5000);
    return m_network->get(request);
}

void HdHomeRun::refresh() {
    const int generation = ++m_generation;
    if (m_address.isEmpty()) {
        finish(tr("No tuner address set"));
        return;
    }
    setLoading(true);
    QNetworkReply *reply = get(QStringLiteral("http://%1/discover.json").arg(m_address));
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation] {
        reply->deleteLater();
        // A reply for an address the user has since changed is stale.
        if (generation != m_generation)
            return;
        if (reply->error() != QNetworkReply::NoError) {
            finish(tr("Can't reach an HDHomeRun at %1: %2").arg(m_address, reply->errorString()));
            return;
        }
        const QJsonObject device = QJsonDocument::fromJson(reply->readAll()).object();
        if (device.isEmpty()) {
            finish(tr("%1 didn't answer like an HDHomeRun").arg(m_address));
            return;
        }
        m_deviceName = device.value("FriendlyName").toString("HDHomeRun");
        m_tunerCount = device.value("TunerCount").toInt();
        emit deviceChanged();
        const QString lineup = device.value("LineupURL").toString(QStringLiteral("http://%1/lineup.json").arg(m_address));
        fetchLineup(lineup, generation);
    });
}

void HdHomeRun::fetchLineup(const QString &url, int generation) {
    QNetworkReply *reply = get(url);
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation] {
        reply->deleteLater();
        if (generation != m_generation)
            return;
        if (reply->error() != QNetworkReply::NoError) {
            finish(tr("Couldn't load the channel lineup: %1").arg(reply->errorString()));
            return;
        }
        QString error;
        m_channels = parseLineup(reply->readAll(), &error);
        emit channelsChanged();
        if (error.isEmpty())
            pollStatus();
        finish(error);
    });
}

void HdHomeRun::setPolling(bool polling) {
    if (polling)
        m_poll.start();
    else
        m_poll.stop();
}

void HdHomeRun::pollStatus() {
    if (m_address.isEmpty() || m_statusReply)
        return;
    QNetworkReply *reply = get(QStringLiteral("http://%1/status.json").arg(m_address));
    m_statusReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError)
            return;
        const int inUse = parseTunersInUse(reply->readAll());
        if (inUse >= 0 && inUse != m_tunersInUse) {
            m_tunersInUse = inUse;
            emit tunersChanged();
        }
    });
}

void HdHomeRun::finish(const QString &error) {
    if (error != m_error) {
        m_error = error;
        emit errorChanged();
    }
    setLoading(false);
    emit refreshed();
}

void HdHomeRun::setLoading(bool loading) {
    if (loading == m_loading)
        return;
    m_loading = loading;
    emit loadingChanged();
}

QVariantList HdHomeRun::parseLineup(const QByteArray &json, QString *error) {
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (!document.isArray()) {
        if (error)
            *error = tr("The channel lineup isn't valid JSON");
        return {};
    }
    QVariantList channels;
    for (const QJsonValue &value : document.array()) {
        const QJsonObject entry = value.toObject();
        const QString url = entry.value("URL").toString();
        if (url.isEmpty())
            continue;
        const QString audio = entry.value("AudioCodec").toString();
        const bool drm = entry.value("DRM").toInt() == 1;
        channels.append(QVariantMap{
            {"number", entry.value("GuideNumber").toString()},
            {"name", entry.value("GuideName").toString()},
            {"url", url},
            {"videoCodec", entry.value("VideoCodec").toString()},
            {"audioCodec", audio},
            {"hd", entry.value("HD").toInt() == 1},
            {"drm", drm},
            // Encrypted ATSC 3.0 channels only play on certified apps.
            {"playable", !drm},
            // FFmpeg has no AC-4 decoder, so those channels play silent.
            {"silent", audio.compare("AC4", Qt::CaseInsensitive) == 0},
        });
    }
    return channels;
}

int HdHomeRun::parseTunersInUse(const QByteArray &json) {
    const QJsonDocument document = QJsonDocument::fromJson(json);
    if (!document.isArray())
        return -1;
    int inUse = 0;
    for (const QJsonValue &value : document.array()) {
        const QJsonObject tuner = value.toObject();
        if (tuner.contains("VctNumber") || tuner.contains("TargetIP") || tuner.contains("Frequency"))
            ++inUse;
    }
    return inUse;
}

QVariantMap HdHomeRun::adjacentChannel(const QString &url, int step) const {
    return adjacentIn(m_channels, url, step);
}

QVariantMap HdHomeRun::adjacentIn(const QVariantList &channels, const QString &url, int step) {
    int index = -1;
    for (int i = 0; i < channels.size(); ++i)
        if (channels.at(i).toMap().value("url").toString() == url)
            index = i;
    if (index < 0 || step == 0)
        return {};
    const int count = channels.size();
    const int direction = step > 0 ? 1 : -1;
    for (int i = 1; i < count; ++i) {
        const QVariantMap channel = channels.at(((index + direction * i) % count + count) % count).toMap();
        if (channel.value("playable").toBool())
            return channel;
    }
    return {};
}

bool HdHomeRun::ownsUrl(const QString &url) const {
    return !m_address.isEmpty() && QUrl(url).host() == QUrl("http://" + m_address).host();
}
