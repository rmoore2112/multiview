#include "backend.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

QVariantMap Tile::toMap() const {
    QVariantMap map{{"url", url}, {"number", number}, {"name", name}, {"silent", silent}};
    if (!id.isEmpty())
        map.insert("id", id);
    return map;
}

Tile Tile::fromMap(const QVariantMap &map) {
    return {map.value("url").toString().trimmed(), map.value("number").toString(), map.value("name").toString(),
            map.value("silent").toBool(), map.value("id").toString()};
}

Backend::Backend(const QString &configPath, QObject *parent)
    : QAbstractListModel(parent), m_configPath(configPath.isEmpty() ? defaultConfigPath() : configPath) {
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(300);
    connect(&m_saveTimer, &QTimer::timeout, this, &Backend::save);
    load();
}

Backend::~Backend() {
    if (m_saveTimer.isActive())
        save();
}

QString Backend::defaultConfigPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/multiview/multiview.json";
}

int Backend::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_tiles.size();
}

QVariant Backend::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_tiles.size())
        return {};
    const Tile &tile = m_tiles.at(index.row());
    switch (role) {
    case UrlRole: return tile.url;
    case NumberRole: return tile.number;
    case NameRole: return tile.name;
    case SilentRole: return tile.silent;
    case ChannelIdRole: return tile.id;
    default: return {};
    }
}

QHash<int, QByteArray> Backend::roleNames() const {
    return {{UrlRole, "url"}, {NumberRole, "number"}, {NameRole, "name"}, {SilentRole, "silent"},
            {ChannelIdRole, "channelId"}};
}

void Backend::setMuted(bool muted) {
    if (muted == m_muted)
        return;
    m_muted = muted;
    emit mutedChanged();
    scheduleSave();
}

void Backend::setVolume(int volume) {
    volume = qBound(0, volume, 130);
    if (volume == m_volume)
        return;
    m_volume = volume;
    emit volumeChanged();
    scheduleSave();
}

void Backend::setHdhomerunAddress(const QString &address) {
    const QString value = address.trimmed();
    if (value.isEmpty() || value == m_hdhomerunAddress)
        return;
    m_hdhomerunAddress = value;
    emit hdhomerunAddressChanged();
    scheduleSave();
}

void Backend::setPlaylistUrl(const QString &url) {
    const QString value = url.trimmed();
    if (value == m_playlistUrl)
        return;
    m_playlistUrl = value;
    emit playlistUrlChanged();
    scheduleSave();
}

void Backend::setServerAddress(const QString &address) {
    const QString value = address.trimmed();
    if (value == m_serverAddress)
        return;
    m_serverAddress = value;
    emit serverAddressChanged();
    scheduleSave();
}

void Backend::setLogos(bool logos) {
    if (logos == m_logos)
        return;
    m_logos = logos;
    emit logosChanged();
    scheduleSave();
}

QVariantList Backend::tileMaps() const {
    QVariantList list;
    for (const Tile &tile : m_tiles)
        list.append(tile.toMap());
    return list;
}

QVariantList Backend::lastGrid() const {
    QVariantList list;
    for (const Tile &tile : m_lastGrid)
        list.append(tile.toMap());
    return list;
}

void Backend::putAway() {
    if (m_tiles.isEmpty())
        return;
    m_lastGrid = m_tiles;
    emit lastGridChanged();
    edit({});
}

QList<Tile> Backend::resolved(QList<Tile> tiles) const {
    if (m_resolver)
        for (Tile &tile : tiles)
            tile = m_resolver(tile);
    return tiles;
}

void Backend::resolve() {
    if (const QList<Tile> last = resolved(m_lastGrid); last != m_lastGrid) {
        m_lastGrid = last;
        emit lastGridChanged();
    }
    const QList<Tile> tiles = resolved(m_tiles);
    if (tiles != m_tiles)
        apply(tiles);
}

void Backend::setTiles(const QVariantList &maps) {
    QList<Tile> tiles;
    for (const QVariant &map : maps)
        if (const Tile tile = Tile::fromMap(map.toMap()); !tile.url.isEmpty())
            tiles.append(tile);
    if (!tiles.isEmpty() && resolved(tiles) != m_tiles)
        edit(tiles);
}

int Backend::addTile(const QVariantMap &map) {
    const Tile tile = Tile::fromMap(map);
    if (tile.url.isEmpty())
        return -1;
    QList<Tile> tiles = m_tiles;
    tiles.append(tile);
    edit(tiles);
    return tiles.size() - 1;
}

int Backend::addUrl(const QString &text) {
    const QUrl url = QUrl::fromUserInput(text.trimmed());
    if (!url.isValid() || url.scheme().isEmpty())
        return -1;
    QString name = url.fileName();
    if (name.isEmpty())
        name = url.host();
    return addTile({{"url", url.toString()}, {"name", name.isEmpty() ? url.toString() : name}});
}

void Backend::replaceTile(int index, const QVariantMap &map) {
    const Tile tile = Tile::fromMap(map);
    if (index < 0 || index >= m_tiles.size() || tile.url.isEmpty() || m_tiles.at(index) == tile)
        return;
    QList<Tile> tiles = m_tiles;
    tiles[index] = tile;
    edit(tiles);
}

void Backend::removeTile(int index) {
    if (index < 0 || index >= m_tiles.size())
        return;
    QList<Tile> tiles = m_tiles;
    tiles.removeAt(index);
    edit(tiles);
}

void Backend::moveTile(int from, int to) {
    if (from < 0 || to < 0 || from >= m_tiles.size() || to >= m_tiles.size() || from == to)
        return;
    m_undo.append(m_tiles);
    m_redo.clear();
    // A real move rather than remove-and-insert, so both streams keep playing.
    beginMoveRows({}, from, from, {}, to > from ? to + 1 : to);
    m_tiles.move(from, to);
    endMoveRows();
    emit historyChanged();
    scheduleSave();
}

void Backend::swapTiles(int a, int b) {
    if (a < 0 || b < 0 || a >= m_tiles.size() || b >= m_tiles.size() || a == b)
        return;
    if (a > b)
        std::swap(a, b);
    m_undo.append(m_tiles);
    m_redo.clear();
    // Two real moves rather than rewriting rows, so both streams keep playing
    // through the swap.
    beginMoveRows({}, a, a, {}, b + 1);
    m_tiles.move(a, b);
    endMoveRows();
    if (b - 1 != a) {
        beginMoveRows({}, b - 1, b - 1, {}, a);
        m_tiles.move(b - 1, a);
        endMoveRows();
    }
    emit historyChanged();
    scheduleSave();
}

QVariantMap Backend::tile(int index) const {
    return index >= 0 && index < m_tiles.size() ? m_tiles.at(index).toMap() : QVariantMap();
}

void Backend::undo() {
    if (m_undo.isEmpty())
        return;
    m_redo.append(m_tiles);
    apply(m_undo.takeLast());
    emit historyChanged();
}

void Backend::redo() {
    if (m_redo.isEmpty())
        return;
    m_undo.append(m_tiles);
    apply(m_redo.takeLast());
    emit historyChanged();
}

QVariantList Backend::presets() const {
    QVariantList list;
    for (auto it = m_presets.cbegin(); it != m_presets.cend(); ++it) {
        QStringList names;
        for (const Tile &tile : it.value())
            names << (tile.number.isEmpty() ? tile.name : tile.number + " " + tile.name);
        list.append(QVariantMap{{"name", it.key()},
                                {"count", it.value().size()},
                                {"summary", names.join(QStringLiteral(" · "))},
                                {"isDefault", it.key() == m_defaultPreset}});
    }
    return list;
}

bool Backend::savePreset(const QString &name) {
    const QString key = name.trimmed();
    if (key.isEmpty() || m_tiles.isEmpty())
        return false;
    m_presets.insert(key, m_tiles);
    emit presetsChanged();
    scheduleSave();
    return true;
}

bool Backend::loadPreset(const QString &name) {
    const auto it = m_presets.constFind(name.trimmed());
    if (it == m_presets.cend())
        return false;
    if (resolved(it.value()) != m_tiles)
        edit(it.value());
    return true;
}

void Backend::deletePreset(const QString &name) {
    const QString key = name.trimmed();
    if (!m_presets.remove(key))
        return;
    if (m_defaultPreset == key)
        m_defaultPreset.clear();
    emit presetsChanged();
    scheduleSave();
}

void Backend::setDefaultPreset(const QString &name) {
    const QString key = name.trimmed();
    if ((!key.isEmpty() && !m_presets.contains(key)) || key == m_defaultPreset)
        return;
    m_defaultPreset = key;
    emit presetsChanged();
    scheduleSave();
}

void Backend::edit(const QList<Tile> &tiles) {
    m_undo.append(m_tiles);
    m_redo.clear();
    apply(resolved(tiles));
    emit historyChanged();
}

// Changes only the rows between the common start and end of the two lists.
// Replacing a tile in place updates its row instead of recreating it.
void Backend::apply(const QList<Tile> &tiles) {
    const int oldCount = m_tiles.size(), newCount = tiles.size();
    int prefix = 0;
    while (prefix < oldCount && prefix < newCount && m_tiles.at(prefix) == tiles.at(prefix))
        ++prefix;
    int suffix = 0;
    while (suffix < oldCount - prefix && suffix < newCount - prefix
           && m_tiles.at(oldCount - 1 - suffix) == tiles.at(newCount - 1 - suffix))
        ++suffix;

    const int removed = oldCount - prefix - suffix, inserted = newCount - prefix - suffix;
    const int changed = qMin(removed, inserted);
    for (int i = 0; i < changed; ++i)
        m_tiles[prefix + i] = tiles.at(prefix + i);
    if (changed > 0)
        emit dataChanged(index(prefix), index(prefix + changed - 1));

    const int start = prefix + changed;
    if (removed > changed) {
        beginRemoveRows({}, start, prefix + removed - 1);
        m_tiles.remove(start, removed - changed);
        endRemoveRows();
    } else if (inserted > changed) {
        beginInsertRows({}, start, prefix + inserted - 1);
        for (int i = start; i < prefix + inserted; ++i)
            m_tiles.insert(i, tiles.at(i));
        endInsertRows();
    }

    if (oldCount != newCount)
        emit countChanged();
    scheduleSave();
}

QString Backend::describeFailure(const QString &error) const {
    // An HDHomeRun answers 503 when every tuner is busy (or the channel's
    // signal can't be locked); that's the case people hit most.
    if (error.contains("503"))
        return tr("All tuners are busy, or the channel has no signal");
    if (error.contains("404"))
        return tr("The tuner doesn't have this channel");
    if (error.contains("504"))
        return tr("The channel isn't sending anything");
    if (error.contains("refused", Qt::CaseInsensitive) || error.contains("timed out", Qt::CaseInsensitive)
        || error.contains("No route", Qt::CaseInsensitive) || error.contains("resolve", Qt::CaseInsensitive))
        return tr("Can't reach the stream");
    return error;
}

void Backend::scheduleSave() {
    m_saveTimer.start();
}

void Backend::load() {
    QFile file(m_configPath);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    if (root.contains("hdhomerun"))
        m_hdhomerunAddress = root.value("hdhomerun").toString(m_hdhomerunAddress);
    m_playlistUrl = root.value("playlist").toString();
    m_serverAddress = root.value("server").toString();
    m_logos = root.value("logos").toBool(true);
    m_muted = root.value("muted").toBool();
    m_volume = qBound(0, root.value("volume").toInt(100), 130);
    auto readTiles = [](const QJsonArray &array) {
        QList<Tile> tiles;
        for (const QJsonValue &value : array) {
            const Tile tile = Tile::fromMap(value.toObject().toVariantMap());
            if (!tile.url.isEmpty())
                tiles.append(tile);
        }
        return tiles;
    };
    m_tiles = readTiles(root.value("tiles").toArray());
    const QJsonObject presets = root.value("presets").toObject();
    for (auto it = presets.begin(); it != presets.end(); ++it)
        m_presets.insert(it.key(), readTiles(it.value().toArray()));
    m_defaultPreset = root.value("defaultPreset").toString();
    if (!m_presets.contains(m_defaultPreset))
        m_defaultPreset.clear();
    // The default preset wins over whatever was on screen at the last quit.
    if (!m_defaultPreset.isEmpty())
        m_tiles = m_presets.value(m_defaultPreset);
}

// Written beside the target and renamed over it, so a crash never leaves a
// half-written file.
void Backend::save() {
    m_saveTimer.stop();
    auto writeTiles = [](const QList<Tile> &list) {
        QJsonArray array;
        for (const Tile &tile : list)
            array.append(QJsonObject::fromVariantMap(tile.toMap()));
        return array;
    };
    QJsonObject presets;
    for (auto it = m_presets.cbegin(); it != m_presets.cend(); ++it)
        presets.insert(it.key(), writeTiles(it.value()));
    // Quitting from the start menu keeps the grid it offers.
    QJsonObject root{{"hdhomerun", m_hdhomerunAddress}, {"muted", m_muted}, {"volume", m_volume},
                     {"tiles", writeTiles(m_tiles.isEmpty() ? m_lastGrid : m_tiles)}, {"presets", presets}};
    if (!m_playlistUrl.isEmpty())
        root.insert("playlist", m_playlistUrl);
    if (!m_serverAddress.isEmpty())
        root.insert("server", m_serverAddress);
    if (!m_logos)
        root.insert("logos", false);
    if (!m_defaultPreset.isEmpty())
        root.insert("defaultPreset", m_defaultPreset);

    QDir().mkpath(QFileInfo(m_configPath).absolutePath());
    QSaveFile file(m_configPath);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(root).toJson());
    file.commit();
}
