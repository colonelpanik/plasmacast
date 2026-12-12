#pragma once

#include <QDate>
#include <QDateTime>
#include <QJsonObject>
#include <QMetaType>
#include <QString>
#include <QVariantMap>
#include <QVector>
#include <QtQml/qqmlregistration.h>

namespace PlasmaCast {

struct LocationInfo {
    Q_GADGET
    QML_VALUE_TYPE(locationInfo)
    Q_PROPERTY(QString id MEMBER id)
    Q_PROPERTY(QString name MEMBER name)
    Q_PROPERTY(QString region MEMBER region)
    Q_PROPERTY(QString country MEMBER country)
    Q_PROPERTY(QString countryCode MEMBER countryCode)
    Q_PROPERTY(double latitude MEMBER latitude)
    Q_PROPERTY(double longitude MEMBER longitude)
    Q_PROPERTY(QString timezone MEMBER timezone)
    Q_PROPERTY(QString displayName READ displayName CONSTANT)

public:
    QString id;
    QString name;
    QString region;
    QString country;
    QString countryCode;
    double latitude = 0.0;
    double longitude = 0.0;
    QString timezone = QStringLiteral("auto");

    bool isValid() const { return !name.isEmpty(); }

    QString displayName() const;
    QJsonObject toJson() const;
    static LocationInfo fromJson(const QJsonObject &obj);

    bool operator==(const LocationInfo &other) const;
};

struct CurrentWeather {
    Q_GADGET
    QML_VALUE_TYPE(currentWeather)
    Q_PROPERTY(bool valid MEMBER valid)
    Q_PROPERTY(double temperatureC MEMBER temperatureC)
    Q_PROPERTY(double feelsLikeC MEMBER feelsLikeC)
    Q_PROPERTY(int humidity MEMBER humidity)
    Q_PROPERTY(double dewPointC MEMBER dewPointC)
    Q_PROPERTY(double pressureHpa MEMBER pressureHpa)
    Q_PROPERTY(double windSpeedKmh MEMBER windSpeedKmh)
    Q_PROPERTY(double windGustsKmh MEMBER windGustsKmh)
    Q_PROPERTY(int windDirectionDeg MEMBER windDirectionDeg)
    Q_PROPERTY(double uvIndex MEMBER uvIndex)
    Q_PROPERTY(int cloudCover MEMBER cloudCover)
    Q_PROPERTY(double precipitationMm MEMBER precipitationMm)
    Q_PROPERTY(double visibilityKm MEMBER visibilityKm)
    Q_PROPERTY(int wmoCode MEMBER wmoCode)
    Q_PROPERTY(QString conditionText MEMBER conditionText)
    Q_PROPERTY(QString iconName MEMBER iconName)
    Q_PROPERTY(bool isDay MEMBER isDay)
    Q_PROPERTY(QDateTime updatedAt MEMBER updatedAt)
    Q_PROPERTY(QString providerName MEMBER providerName)

public:
    bool valid = false;
    double temperatureC = 0.0;
    double feelsLikeC = 0.0;
    int humidity = 0;
    double dewPointC = 0.0;
    double pressureHpa = 1013.25;
    double windSpeedKmh = 0.0;
    double windGustsKmh = 0.0;
    int windDirectionDeg = 0;
    double uvIndex = 0.0;
    int cloudCover = 0;
    double precipitationMm = 0.0;
    double visibilityKm = 10.0;
    int wmoCode = 0;
    QString conditionText;
    QString iconName = QStringLiteral("weather-clear");
    bool isDay = true;
    QDateTime updatedAt;
    QString providerName;

    QJsonObject toJson() const;
    static CurrentWeather fromJson(const QJsonObject &obj);
};

struct CityWeatherSummary {
    bool valid = false;
    double temperatureC = 0.0;
    int wmoCode = 0;
    bool isDay = true;
    QString conditionText;
    QString iconName = QStringLiteral("weather-few-clouds");
    double windSpeedKmh = 0.0;
    int humidity = 0;
    QString timezone;
};

struct HourlyForecast {
    QDateTime timestamp;
    double temperatureC = 0.0;
    double feelsLikeC = 0.0;
    int precipitationProb = 0;
    double precipitationMm = 0.0;
    double windSpeedKmh = 0.0;
    double windGustsKmh = 0.0;
    int windDirectionDeg = 0;
    double pressureHpa = 1013.25;
    int cloudCover = 0;
    int wmoCode = 0;
    QString iconName = QStringLiteral("weather-clear");
    bool isDay = true;
};

struct DailyForecast {
    QDate date;
    double tempMaxC = 0.0;
    double tempMinC = 0.0;
    int precipitationProbMax = 0;
    double precipitationSumMm = 0.0;
    double windSpeedMaxKmh = 0.0;
    double uvIndexMax = 0.0;
    QDateTime sunrise;
    QDateTime sunset;
    int wmoCode = 0;
    QString iconName = QStringLiteral("weather-clear");
    QString conditionText;
};

struct WeatherBundle {
    CurrentWeather current;
    QVector<HourlyForecast> hourly;
    QVector<DailyForecast> daily;
    QString timezone;

    QJsonObject toJson() const;
    static WeatherBundle fromJson(const QJsonObject &obj);
};

class WeatherUtils {
public:
    static QString wmoToDescription(int wmoCode);
    static QString wmoToIconName(int wmoCode, bool isDay);
    static int owmConditionToWmo(int owmId);
    static QString windCompassDirection(int degrees);
    static double celsiusToFahrenheit(double c);
    static double kmhToMph(double kmh);
    static double hpaToInHg(double hpa);
    static double mmToInches(double mm);
    static double kmToMiles(double km);
    static double computeDewPointC(double tempC, int humidityPercent);
    static double moonCycleFraction(const QDateTime &utc);
    static QString moonPhaseName(const QDateTime &utc);
    static QString moonPhaseGlyph(const QDateTime &utc);
    static int moonIlluminationPercent(const QDateTime &utc);
    static QString aqiCategory(int usAqi);
    static QString dewPointComfort(double dewPointC);
    static QString dewPointComfort(double dewPointC, double tempC, int humidityPercent);
    static QString precipType(int wmoCode, double tempC);
    static QString formatClock(const QDateTime &dt, bool use12h, bool includeMinutes = true);
    static QVariantMap computeAstronomyDetails(double latitude,
                                               const QDateTime &sunrise,
                                               const QDateTime &sunset,
                                               const QDateTime &tomorrowSunrise,
                                               const QDateTime &tomorrowSunset,
                                               int nightCloudCover,
                                               int nightMaxPrecipProb,
                                               double visibilityKm,
                                               const QDateTime &nowUtc,
                                               bool use12h,
                                               const QDateTime &localNow = QDateTime());
};

} // namespace PlasmaCast

Q_DECLARE_METATYPE(PlasmaCast::LocationInfo)
Q_DECLARE_METATYPE(PlasmaCast::CurrentWeather)
