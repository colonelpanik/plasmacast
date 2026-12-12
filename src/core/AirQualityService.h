#pragma once

#include "WeatherTypes.h"

#include <QObject>
#include <QString>
#include <QVariantMap>

class QNetworkAccessManager;

namespace PlasmaCast {

class AirQualityService : public QObject {
    Q_OBJECT

public:
    explicit AirQualityService(QNetworkAccessManager *nam, QObject *parent = nullptr);

    int currentUsAqi() const { return m_currentUsAqi; }
    double currentPm25() const { return m_currentPm25; }
    QString currentAqiCategory() const;
    QVariantMap airQualityDetails() const { return m_airQualityDetails; }

    void setCachedValues(int usAqi, double pm25);
    void fetchForLocation(const LocationInfo &location);

Q_SIGNALS:
    void aqiChanged();
    void aqiUpdatedForSnapshot();

private:
    QNetworkAccessManager *m_nam = nullptr;
    QString m_activeLocId;
    int m_currentUsAqi = -1;
    double m_currentPm25 = 0.0;
    QVariantMap m_airQualityDetails;
};

} // namespace PlasmaCast
