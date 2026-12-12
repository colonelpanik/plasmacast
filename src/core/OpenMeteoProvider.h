#pragma once

#include "WeatherTypes.h"

#include <QObject>
#include <QVariantMap>
#include <functional>

class QNetworkAccessManager;

namespace PlasmaCast {

class OpenMeteoProvider : public QObject {
    Q_OBJECT

public:
    explicit OpenMeteoProvider(QNetworkAccessManager *nam, QObject *parent = nullptr);

    void fetchWeather(const LocationInfo &location,
                      const QString &optionalApiKey,
                      std::function<void(const WeatherBundle &, const QString &)> callback);

    void fetchViewportGrid(double north,
                           double south,
                           double east,
                           double west,
                           int rows,
                           int cols,
                           const QString &optionalApiKey,
                           std::function<void(const QVariantMap &, const QString &)> callback);

    void fetchAirQualityGrid(double north,
                             double south,
                             double east,
                             double west,
                             int rows,
                             int cols,
                             std::function<void(const QVariantMap &, const QString &)> callback);

    void fetchSteeringWindGrid(double north,
                               double south,
                               double east,
                               double west,
                               int rows,
                               int cols,
                               const QString &optionalApiKey,
                               std::function<void(const QVariantMap &, const QString &)> callback);

    static bool parseForecastJson(const QByteArray &data,
                                  WeatherBundle &out,
                                  QString &errorOut);

    static bool parseGridJson(const QByteArray &data,
                              double north,
                              double south,
                              double east,
                              double west,
                              int rows,
                              int cols,
                              QVariantMap &out,
                              QString &errorOut);

    static bool parseAirQualityGridJson(const QByteArray &data,
                                        double north,
                                        double south,
                                        double east,
                                        double west,
                                        int rows,
                                        int cols,
                                        QVariantMap &out,
                                        QString &errorOut);

    static bool parseSteeringWindGridJson(const QByteArray &data,
                                          double north,
                                          double south,
                                          double east,
                                          double west,
                                          int rows,
                                          int cols,
                                          QVariantMap &out,
                                          QString &errorOut);

private:
    QNetworkAccessManager *m_nam = nullptr;
};

} // namespace PlasmaCast
