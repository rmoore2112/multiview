#include "server.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

namespace {

QString withId(const QString &base, const char *path, const QString &id) {
    return base + path + QString::fromLatin1(QUrl::toPercentEncoding(id, ":"));
}

} // namespace

Server::Server(QObject *parent) : QObject(parent), m_network(new QNetworkAccessManager(this)) {
    // Notices a server that comes back, and grids saved from a phone.
    m_poll.setInterval(15000);
    connect(&m_poll, &QTimer::timeout, this, [this] { poll(!m_connected); });
}

QString Server::baseUrl(const QString &address) {
    QString value = address.trimmed();
    while (value.endsWith('/'))
        value.chop(1);
    if (value.isEmpty() || value.contains("://"))
        return value;
    static const QRegularExpression port(R"(:\d+$)");
    return "http://" + value + (value.contains(port) ? "" : ":8791");
}

QString Server::idFromUrl(const QString &url) {
    static const QRegularExpression tuner(R"(^http://[^/]+/auto/v([\d.]+)$)");
    static const QRegularExpression other(R"(^https?://[^/]+(/.+)$)");
    if (const auto match = tuner.match(url); match.hasMatch())
        return "hd:" + match.captured(1);
    if (const auto match = other.match(url); match.hasMatch())
        return "tv:" + QString::fromLatin1(QCryptographicHash::hash(match.captured(1).toUtf8(), QCryptographicHash::Sha1).toHex().left(12));
    return {};
}

QVariantList Server::parseChannels(const QByteArray &json, const QString &base) {
    QVariantList channels;
    for (const QJsonValue &value : QJsonDocument::fromJson(json).array()) {
        const QJsonObject channel = value.toObject();
        const QString id = channel.value("id").toString();
        if (id.isEmpty())
            continue;
        channels.append(QVariantMap{
            {"id", id},
            {"number", channel.value("number").toString()},
            {"name", channel.value("name").toString()},
            {"url", withId(base, "/api/play?id=", id)},
            {"logo", channel.value("art").toString()},
            {"videoCodec", QString()},
            {"audioCodec", QString()},
            {"hd", false},
            {"drm", false},
            {"playable", true},
            {"silent", !channel.value("audio").toBool(true)},
        });
    }
    return channels;
}

QVariantList Server::parseLibrary(const QByteArray &json) {
    QVariantList entries;
    for (const QJsonValue &value : QJsonDocument::fromJson(json).array()) {
        const QJsonObject section = value.toObject();
        QString heading = section.value("title").toString();
        for (const QJsonValue &item : section.value("items").toArray()) {
            QVariantMap entry = item.toObject().toVariantMap();
            if (entry.value("art").toString().isEmpty())
                entry.insert("art", QString());
            entry.insert("heading", heading);
            entry.insert("year", entry.value("year").toInt());
            entries.append(entry);
            heading.clear();
        }
    }
    return entries;
}

void Server::setAddress(const QString &address) {
    const QString value = address.trimmed();
    if (value == m_address)
        return;
    m_address = value;
    m_base = baseUrl(value);
    ++m_generation;
    ++m_browse;
    m_library.clear();
    m_libraryLoading = false;
    m_libraryError.clear();
    m_channels.clear();
    m_presets.clear();
    setState(false, false, {});
    emit addressChanged();
    emit channelsChanged();
    emit presetsChanged();
    emit libraryChanged();
    if (m_base.isEmpty()) {
        m_poll.stop();
        return;
    }
    refresh();
    m_poll.start();
}

void Server::finish(QNetworkReply *reply, const Done &done) {
    const int generation = m_generation;
    connect(reply, &QNetworkReply::finished, this, [this, reply, done, generation] {
        reply->deleteLater();
        // An answer from a server the user has since changed is stale.
        if (generation != m_generation)
            return;
        const QByteArray body = reply->readAll();
        if (reply->error() == QNetworkReply::NoError)
            return done(body, {});
        // The server says what is wrong in plain words.
        const QString said = QJsonDocument::fromJson(body).object().value("error").toString();
        done(body, !said.isEmpty() ? said : tr("Can't reach the Multiview server: %1").arg(reply->errorString()));
    });
}

void Server::get(const QString &path, const Done &done) {
    QNetworkRequest request{QUrl(m_base + path)};
    request.setTransferTimeout(15000);
    finish(m_network->get(request), done);
}

void Server::act(const QJsonObject &action, const Done &done) {
    QNetworkRequest request{QUrl(m_base + "/api/action")};
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setTransferTimeout(15000);
    finish(m_network->post(request, QJsonDocument(action).toJson(QJsonDocument::Compact)), done);
}

void Server::refresh() {
    if (m_base.isEmpty())
        return;
    setState(m_connected, true, m_error);
    poll(true);
}

void Server::poll(bool channelsToo) {
    get("/api/state", [this, channelsToo](const QByteArray &body, const QString &error) {
        if (!error.isEmpty())
            return setState(false, false, error);
        if (!QJsonDocument::fromJson(body).object().contains("tiles"))
            return setState(false, false, tr("%1 isn't a Multiview server").arg(m_address));
        readState(body);
        if (!channelsToo)
            return setState(true, false, {});
        get("/api/channels", [this](const QByteArray &body, const QString &error) {
            if (!error.isEmpty())
                return setState(false, false, error);
            const QVariantList channels = parseChannels(body, m_base);
            const bool changed = channels != m_channels;
            m_channels = channels;
            setState(true, false, {});
            if (changed)
                emit channelsChanged();
        });
    });
}

void Server::readState(const QByteArray &json) {
    const QJsonObject state = QJsonDocument::fromJson(json).object();
    m_maxTiles = state.value("max").toInt(4);
    m_player = state.value("player").toBool();
    if (m_jellyfin != state.value("jellyfin").toBool()) {
        m_jellyfin = !m_jellyfin;
        emit stateChanged();
    }
    QVariantList presets;
    const QJsonObject saved = state.value("presets").toObject();
    for (auto it = saved.begin(); it != saved.end(); ++it) {
        QStringList names;
        QVariantList tiles;
        for (const QJsonValue &value : it.value().toArray()) {
            const QJsonObject tile = value.toObject();
            const QString id = tile.value("id").toString(), number = tile.value("number").toString(),
                          name = tile.value("name").toString();
            names << (number.isEmpty() ? name : number + " " + name);
            tiles.append(QVariantMap{{"id", id}, {"url", playUrl(id)}, {"number", number}, {"name", name},
                                     {"silent", tile.value("silent").toBool()}});
        }
        presets.append(QVariantMap{{"name", it.key()}, {"count", names.size()}, {"summary", names.join(QStringLiteral(" · "))},
                                   {"isDefault", false}, {"shared", true}, {"tiles", tiles}});
    }
    if (presets != m_presets) {
        m_presets = presets;
        emit presetsChanged();
    }
}

void Server::setState(bool connected, bool loading, const QString &error) {
    if (connected == m_connected && loading == m_loading && error == m_error)
        return;
    m_connected = connected;
    m_loading = loading;
    m_error = error;
    emit stateChanged();
}

void Server::browse(const QString &folder, const QString &search) {
    QUrlQuery query;
    if (!folder.isEmpty())
        query.addQueryItem("in", folder.startsWith("jf:") ? folder.mid(3) : folder);
    if (!search.trimmed().isEmpty())
        query.addQueryItem("search", QString::fromLatin1(QUrl::toPercentEncoding(search.trimmed())));
    m_libraryLoading = true;
    m_libraryError.clear();
    emit libraryChanged();
    // Only the latest question counts, however late the others are answered.
    const int turn = ++m_browse;
    get("/api/jellyfin?" + query.toString(QUrl::FullyEncoded), [this, turn](const QByteArray &body, const QString &error) {
        if (turn != m_browse)
            return;
        m_libraryLoading = false;
        m_libraryError = error;
        m_library = error.isEmpty() ? parseLibrary(body) : QVariantList();
        emit libraryChanged();
    });
}

void Server::lookup(const QString &id) {
    get(withId({}, "/api/item?id=", id), [this, id](const QByteArray &body, const QString &error) {
        if (error.isEmpty())
            emit itemFound(id, QJsonDocument::fromJson(body).object().toVariantMap());
        else
            emit itemFailed(id, error);
    });
}

void Server::savePlace(const QString &id, double position) {
    if (!m_base.isEmpty())
        act({{"action", "place"}, {"id", id}, {"position", position}}, [](const QByteArray &, const QString &) {});
}

QString Server::whyNot(const QVariantList &tiles) const {
    if (!m_connected)
        return m_base.isEmpty() ? tr("Add the Multiview server's address first") : tr("The Multiview server isn't answering");
    if (tiles.isEmpty())
        return tr("Add a channel first");
    if (tiles.size() > m_maxTiles)
        return tr("The TV shows up to %1 channels at once").arg(m_maxTiles);
    for (const QVariant &tile : tiles)
        if (tile.toMap().value("id").toString().isEmpty())
            return tr("The TV can't show “%1”: the server doesn't have it").arg(tile.toMap().value("name").toString());
    return {};
}

void Server::send(const QVariantList &tiles, int audio, const QVariantMap &places) {
    if (m_sending)
        return;
    if (const QString problem = whyNot(tiles); !problem.isEmpty()) {
        emit failed(problem);
        return;
    }
    // The places go first: the TV picks each video up where Jellyfin has it.
    QList<QJsonObject> actions;
    for (auto it = places.cbegin(); it != places.cend(); ++it)
        actions.append({{"action", "place"}, {"id", it.key()}, {"position", it.value().toDouble()}});
    QJsonArray ids;
    for (const QVariant &tile : tiles)
        ids.append(tile.toMap().value("id").toString());
    actions.append({{"action", "start"}, {"ids", ids}, {"audio", qBound(0, audio, int(tiles.size()) - 1)}});
    setSending(true);
    sendNext(actions);
}

void Server::sendNext(QList<QJsonObject> actions) {
    const QJsonObject action = actions.takeFirst();
    act(action, [this, actions](const QByteArray &body, const QString &error) {
        if (!error.isEmpty()) {
            setSending(false);
            emit failed(error);
        } else if (!actions.isEmpty()) {
            sendNext(actions);
        } else {
            readState(body);
            setSending(false);
            emit sent(m_player);
        }
    });
}

void Server::setSending(bool sending) {
    if (sending == m_sending)
        return;
    m_sending = sending;
    emit sendingChanged();
}

void Server::savePreset(const QString &name, const QVariantList &tiles) {
    if (const QString problem = whyNot(tiles); !problem.isEmpty()) {
        emit failed(problem);
        return;
    }
    QJsonArray ids;
    for (const QVariant &tile : tiles)
        ids.append(tile.toMap().value("id").toString());
    act({{"action", "save"}, {"name", name.trimmed()}, {"ids", ids}}, [this](const QByteArray &body, const QString &error) {
        if (error.isEmpty())
            readState(body);
        else
            emit failed(error);
    });
}

void Server::deletePreset(const QString &name) {
    act({{"action", "forget"}, {"name", name}}, [this](const QByteArray &body, const QString &error) {
        if (error.isEmpty())
            readState(body);
        else
            emit failed(error);
    });
}

bool Server::hasPreset(const QString &name) const {
    for (const QVariant &preset : m_presets)
        if (preset.toMap().value("name").toString() == name.trimmed())
            return true;
    return false;
}

QVariantList Server::presetTiles(const QString &name) const {
    for (const QVariant &preset : m_presets)
        if (preset.toMap().value("name").toString() == name)
            return preset.toMap().value("tiles").toList();
    return {};
}

QString Server::playUrl(const QString &id) const {
    return m_base.isEmpty() ? QString() : withId(m_base, "/api/play?id=", id);
}

QString Server::logoUrl(const QString &id) const {
    if (m_connected && !id.isEmpty())
        for (const QVariant &channel : m_channels)
            if (const QVariantMap map = channel.toMap(); map.value("id").toString() == id)
                return map.value("logo").toString().isEmpty() ? QString() : withId(m_base, "/api/logo?id=", id);
    return {};
}

QString Server::artUrl(const QString &art) const {
    return m_base.isEmpty() || art.isEmpty() ? QString() : withId(m_base, "/api/art?id=", art);
}

Tile Server::adopt(const Tile &tile) const {
    Tile adopted = tile;
    if (m_base.isEmpty())
        return adopted;
    if (adopted.id.isEmpty()) {
        const QString id = idFromUrl(tile.url);
        for (const QVariant &channel : m_channels)
            if (!id.isEmpty() && channel.toMap().value("id").toString() == id)
                adopted.id = id;
    }
    if (!adopted.id.isEmpty())
        adopted.url = playUrl(adopted.id);
    return adopted;
}
