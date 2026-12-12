#pragma once

#include "WeatherTypes.h"

#include <QHash>
#include <QString>
#include <QVariantList>
#include <QVector>

namespace PlasmaCast {

struct WeatherSnapshot {
    bool valid = false;
    WeatherBundle bundle;
    int usAqi = -1;
    double pm25 = 0.0;
    QVariantList alerts;
};

class SnapshotStore {
public:
    static QString directoryPath();
    static QString filePathForId(const QString &locationId);

    static WeatherSnapshot load(const QString &locationId);
    static void save(const QString &locationId,
                     const WeatherBundle &bundle,
                     int usAqi,
                     double pm25,
                     const QVariantList &alerts);
    static QHash<QString, CityWeatherSummary> loadSavedCitySummaries(const QVector<LocationInfo> &locations);
    static void clearAll();
};

} // namespace PlasmaCast
