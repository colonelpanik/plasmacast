#pragma once

#include "WeatherTypes.h"

#include <QObject>
#include <functional>

class QNetworkAccessManager;

namespace PlasmaCast {

class OpenWeatherMapProvider : public QObject {
    Q_OBJECT

public:
    explicit OpenWeatherMapProvider(QNetworkAccessManager *nam, QObject *parent = nullptr);

    void fetchWeather(const LocationInfo &location,
                      const QString &apiKey,
                      std::function<void(const WeatherBundle &, const QString &)> callback);

    void testApiKey(const QString &apiKey,
                    std::function<void(bool ok, const QString &message)> callback);

    static bool parseCurrentJson(const QByteArray &data,
                                 CurrentWeather &out,
                                 QDateTime *sunriseOut,
                                 QDateTime *sunsetOut,
                                 QString &errorOut);

    static bool parseForecastJson(const QByteArray &data,
                                  QVector<HourlyForecast> &hourlyOut,
                                  QVector<DailyForecast> &dailyOut,
                                  QString &errorOut);

private:
    QNetworkAccessManager *m_nam = nullptr;
};

} // namespace PlasmaCast
