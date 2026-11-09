#pragma once

#include <QAbstractListModel>
#include <QMap>
#include <QTimer>

// One cell of the grid: what it plays and how to label it.
struct Tile {
    QString url;
    QString number;
    QString name;
    bool silent = false;

    bool operator==(const Tile &other) const = default;
    QVariantMap toMap() const;
    static Tile fromMap(const QVariantMap &map);
};

// The grid of streams, as a model QML repeats over, plus the settings that go
// with it. Every edit is saved and can be undone. Edits change only the rows
// they touch, so the other tiles keep playing without a reconnect.
class Backend : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY mutedChanged)
    Q_PROPERTY(int volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(QString hdhomerunAddress READ hdhomerunAddress WRITE setHdhomerunAddress NOTIFY hdhomerunAddressChanged)
    // Each preset as {name, count, summary, isDefault}, sorted by name.
    Q_PROPERTY(QVariantList presets READ presets NOTIFY presetsChanged)
    Q_PROPERTY(QString defaultPreset READ defaultPreset NOTIFY presetsChanged)

public:
    enum Role { UrlRole = Qt::UserRole + 1, NumberRole, NameRole, SilentRole };

    explicit Backend(const QString &configPath = {}, QObject *parent = nullptr);
    ~Backend() override;

    static QString defaultConfigPath();

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_tiles.size(); }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    bool muted() const { return m_muted; }
    void setMuted(bool muted);
    int volume() const { return m_volume; }
    void setVolume(int volume);
    QString hdhomerunAddress() const { return m_hdhomerunAddress; }
    void setHdhomerunAddress(const QString &address);
    QList<Tile> tiles() const { return m_tiles; }
    QVariantList presets() const;
    QString defaultPreset() const { return m_defaultPreset; }

    // Returns the new tile's index.
    Q_INVOKABLE int addTile(const QVariantMap &tile);
    // A tile from a URL someone pasted, named after its host or file.
    Q_INVOKABLE int addUrl(const QString &url);
    Q_INVOKABLE void replaceTile(int index, const QVariantMap &tile);
    Q_INVOKABLE void removeTile(int index);
    Q_INVOKABLE void moveTile(int from, int to);
    // Trades two tiles' places, which is what dragging one onto another does.
    Q_INVOKABLE void swapTiles(int a, int b);
    Q_INVOKABLE QVariantMap tile(int index) const;
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    // Presets are named grids. Saving over an existing name replaces it. The
    // default preset is what opens at launch; without one, the last grid does.
    Q_INVOKABLE bool savePreset(const QString &name);
    Q_INVOKABLE bool loadPreset(const QString &name);
    Q_INVOKABLE void deletePreset(const QString &name);
    Q_INVOKABLE void setDefaultPreset(const QString &name);
    Q_INVOKABLE bool hasPreset(const QString &name) const { return m_presets.contains(name.trimmed()); }

    // Turns a player's raw error line into something a person can act on.
    Q_INVOKABLE QString describeFailure(const QString &error) const;

    void save();

signals:
    void countChanged();
    void historyChanged();
    void mutedChanged();
    void volumeChanged();
    void hdhomerunAddressChanged();
    void presetsChanged();

private:
    void load();
    void edit(const QList<Tile> &tiles);
    void apply(const QList<Tile> &tiles);
    void scheduleSave();

    QString m_configPath;
    QList<Tile> m_tiles;
    QList<QList<Tile>> m_undo, m_redo;
    bool m_muted = false;
    int m_volume = 100;
    QString m_hdhomerunAddress = "192.168.7.20";
    QMap<QString, QList<Tile>> m_presets;
    QString m_defaultPreset;
    QTimer m_saveTimer;
};
