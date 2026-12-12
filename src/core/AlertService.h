#pragma once

#include "WeatherTypes.h"

#include <QObject>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class QNetworkAccessManager;

namespace PlasmaCast {

class AlertService : public QObject {
    Q_OBJECT

public:
    explicit AlertService(QNetworkAccessManager *nam, QObject *parent = nullptr);

    QVariantList activeAlerts() const { return m_activeAlerts; }
    int alertCount() const { return static_cast<int>(m_activeAlerts.size()); }

    void setCachedAlerts(const QVariantList &alerts);
    void clearAlerts();
    void fetchForLocation(const LocationInfo &location, bool use12HourClock, bool notificationsEnabled);

    static QVariantList parseNwsAlertsJson(const QByteArray &jsonData);
    static QVariantList parseEcccAlertsJson(const QByteArray &jsonData,
                                            const QString &fallbackArea,
                                            bool use12h);

Q_SIGNALS:
    void alertsChanged();
    void alertsPersistRequested();

private:
    void enrichMeteoalarmCapDetails(const QString &locId, const QString &capUrl);
    void notifySevereAlerts(const QVariantList &alerts, const QString &locName, bool notificationsEnabled);
    void sendDesktopNotification(const QString &title, const QString &body, bool urgent);

    QNetworkAccessManager *m_nam = nullptr;
    QString m_activeLocId;
    QVariantList m_activeAlerts;
    QSet<QString> m_notifiedAlertIds;
};

} // namespace PlasmaCast
