#pragma once

#include "WeatherTypes.h"

#include <QHash>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

namespace PlasmaCast {

class WeatherFormatter {
public:
    static QString formatTemp(double tempC, bool imperial, bool withUnit = true);
    static QString formatWind(double speedKmh, bool imperial);
    static QString formatPressure(double hpa, bool imperial);
    static QString formatPrecip(double mm, bool imperial);
    static QString formatVisibility(double km, bool imperial);

    static QString pressureTrendLabel(const CurrentWeather &current,
                                      const QVector<HourlyForecast> &hourly,
                                      bool imperial);
    static QString dewPointComfortLabel(double dewPointC,
                                        double tempC,
                                        int humidityPercent,
                                        bool imperial);
    static QString nextPrecipSummary(const QString &minutely15Summary,
                                     const QVector<HourlyForecast> &hourly,
                                     bool use12h);
    static QVariantMap astronomyDetails(const LocationInfo &location,
                                        const CurrentWeather &current,
                                        const QVector<HourlyForecast> &hourly,
                                        const QVector<DailyForecast> &daily,
                                        bool use12h);
    static QVariantList hourlyChartSeries(const QVector<HourlyForecast> &hourly,
                                          const QVector<DailyForecast> &daily,
                                          bool imperial,
                                          bool use12h);

    static QHash<QString, CityWeatherSummary> parseBatchedSummariesJson(
        const QByteArray &jsonData, const QVector<LocationInfo> &locations);
    static QVariantMap parseModelComparisonJson(
        const QByteArray &jsonData, bool imperial, bool use12h);
};

} // namespace PlasmaCast
