#pragma once

#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantList>

class QNetworkAccessManager;
class QNetworkReply;

// An HDHomeRun tuner on the network: its name, its channel lineup, and how
// many of its tuners are busy, from the device's own JSON endpoints.
class HdHomeRun : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString address READ address WRITE setAddress NOTIFY addressChanged)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY deviceChanged)
    Q_PROPERTY(int tunerCount READ tunerCount NOTIFY deviceChanged)
    Q_PROPERTY(int tunersInUse READ tunersInUse NOTIFY tunersChanged)
    Q_PROPERTY(QVariantList channels READ channels NOTIFY channelsChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit HdHomeRun(QObject *parent = nullptr);

    QString address() const { return m_address; }
    void setAddress(const QString &address);
    QString deviceName() const { return m_deviceName; }
    int tunerCount() const { return m_tunerCount; }
    int tunersInUse() const { return m_tunersInUse; }
    QVariantList channels() const { return m_channels; }
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }

    // Fetches discover.json, then the lineup. Emits refreshed() either way.
    Q_INVOKABLE void refresh();
    // Watches status.json so the picker can say how many tuners are free.
    void setPolling(bool polling);

    // The next playable channel after (or before, with a negative step) the
    // one at url, wrapping around; empty when url isn't in the lineup.
    Q_INVOKABLE QVariantMap adjacentChannel(const QString &url, int step) const;
    Q_INVOKABLE QVariantMap adjacentChannelIn(const QVariantList &channels, const QString &url, int step) const {
        return adjacentIn(channels, url, step);
    }
    Q_INVOKABLE bool ownsUrl(const QString &url) const;

    // The same step through any list of channels.
    static QVariantMap adjacentIn(const QVariantList &channels, const QString &url, int step);

    static QString normalizeAddress(const QString &address);
    static QVariantList parseLineup(const QByteArray &json, QString *error = nullptr);
    static int parseTunersInUse(const QByteArray &json);

signals:
    void addressChanged();
    void deviceChanged();
    void tunersChanged();
    void channelsChanged();
    void loadingChanged();
    void errorChanged();
    void refreshed();

private:
    QNetworkReply *get(const QString &url);
    void fetchLineup(const QString &url, int generation);
    void pollStatus();
    void finish(const QString &error);
    void setLoading(bool loading);

    QNetworkAccessManager *m_network;
    QString m_address;
    QString m_deviceName;
    int m_tunerCount = 0;
    int m_tunersInUse = 0;
    QVariantList m_channels;
    bool m_loading = false;
    QString m_error;
    int m_generation = 0;
    QTimer m_poll;
    QPointer<QNetworkReply> m_statusReply;
};
