#include "AlertService.h"
#include "GeocodingService.h"
#include "OpenMeteoProvider.h"
#include "OpenWeatherMapProvider.h"
#include "SnapshotStore.h"
#include "WeatherFormatter.h"
#include "WeatherTypes.h"

#include <QFile>
#include <QtTest/QtTest>
#include <cmath>

using namespace PlasmaCast;

class TestProviders : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void testOpenMeteoForecastParsing()
    {
        const QByteArray sample = R"JSON({
            "timezone": "America/New_York",
            "current": {
                "time": "2026-12-08T12:00",
                "temperature_2m": 8.5,
                "relative_humidity_2m": 65,
                "apparent_temperature": 6.2,
                "is_day": 1,
                "precipitation": 0.4,
                "weather_code": 61,
                "cloud_cover": 80,
                "pressure_msl": 1016.4,
                "wind_speed_10m": 18.0,
                "wind_direction_10m": 270,
                "wind_gusts_10m": 28.5
            },
            "hourly": {
                "time": ["2026-12-08T12:00", "2026-12-08T13:00"],
                "temperature_2m": [8.5, 9.1],
                "relative_humidity_2m": [65, 62],
                "dew_point_2m": [2.3, 2.2],
                "precipitation_probability": [70, 50],
                "precipitation": [0.4, 0.1],
                "weather_code": [61, 2],
                "cloud_cover": [80, 45],
                "visibility": [12000, 16000],
                "wind_speed_10m": [18.0, 15.0],
                "wind_direction_10m": [270, 280],
                "uv_index": [2.4, 2.8],
                "is_day": [1, 1]
            },
            "daily": {
                "time": ["2026-12-08", "2026-12-09"],
                "weather_code": [61, 0],
                "temperature_2m_max": [11.0, 13.5],
                "temperature_2m_min": [4.0, 3.2],
                "sunrise": ["2026-12-08T07:08", "2026-12-09T07:09"],
                "sunset": ["2026-12-08T16:29", "2026-12-09T16:29"],
                "uv_index_max": [2.8, 3.1],
                "precipitation_sum": [3.2, 0.0],
                "precipitation_probability_max": [75, 10],
                "wind_speed_10m_max": [24.0, 14.0]
            }
        })JSON";

        WeatherBundle bundle;
        QString err;
        QVERIFY2(OpenMeteoProvider::parseForecastJson(sample, bundle, err), qPrintable(err));
        QVERIFY(bundle.current.valid);
        QCOMPARE(bundle.current.temperatureC, 8.5);
        QCOMPARE(bundle.current.humidity, 65);
        QCOMPARE(bundle.current.wmoCode, 61);
        QCOMPARE(bundle.current.conditionText, QStringLiteral("Light Rain"));
        QCOMPARE(bundle.current.uvIndex, 2.4);
        QCOMPARE(bundle.current.visibilityKm, 12.0);
        QCOMPARE(bundle.hourly.size(), 2);
        QCOMPARE(bundle.daily.size(), 2);
        QCOMPARE(bundle.daily.first().tempMaxC, 11.0);
    }

    void testOpenMeteoGridParsingAndWindVector()
    {
        // 2x2 grid, wind from West (270 deg) at 36 km/h (= 10 m/s) -> flows East (+u = +10, v = 0)
        const QByteArray sample = R"JSON([
            {"hourly":{"time":["2026-12-08T12:00"],"temperature_2m":[10.0],"wind_speed_10m":[36.0],"wind_direction_10m":[270],"cloud_cover":[20],"precipitation":[0.0]}},
            {"hourly":{"time":["2026-12-08T12:00"],"temperature_2m":[12.0],"wind_speed_10m":[36.0],"wind_direction_10m":[270],"cloud_cover":[40],"precipitation":[0.5]}},
            {"hourly":{"time":["2026-12-08T12:00"],"temperature_2m":[14.0],"wind_speed_10m":[36.0],"wind_direction_10m":[180],"cloud_cover":[60],"precipitation":[1.0]}},
            {"hourly":{"time":["2026-12-08T12:00"],"temperature_2m":[16.0],"wind_speed_10m":[36.0],"wind_direction_10m":[180],"cloud_cover":[80],"precipitation":[2.0]}}
        ])JSON";

        QVariantMap grid;
        QString err;
        QVERIFY2(OpenMeteoProvider::parseGridJson(sample, 45.0, 35.0, -70.0, -80.0, 2, 2, grid, err),
                 qPrintable(err));
        QCOMPARE(grid.value(QStringLiteral("rows")).toInt(), 2);
        QCOMPARE(grid.value(QStringLiteral("cols")).toInt(), 2);

        const QVariantList frames = grid.value(QStringLiteral("frames")).toList();
        QCOMPARE(frames.size(), 1);
        const QVariantMap f0 = frames.first().toMap();
        const QVariantList u = f0.value(QStringLiteral("u")).toList();
        const QVariantList v = f0.value(QStringLiteral("v")).toList();
        QCOMPARE(u.size(), 4);
        // Point 0: from West (270 deg) -> +10 m/s eastward, ~0 northward
        QVERIFY(std::abs(u.at(0).toDouble() - 10.0) < 1e-4);
        QVERIFY(std::abs(v.at(0).toDouble()) < 1e-4);
        // Point 2: from South (180 deg) -> ~0 eastward, +10 m/s northward
        QVERIFY(std::abs(u.at(2).toDouble()) < 1e-4);
        QVERIFY(std::abs(v.at(2).toDouble() - 10.0) < 1e-4);
    }

    void testOpenWeatherMapParsing()
    {
        const QByteArray curSample = R"JSON({
            "weather": [{"id": 501, "description": "moderate rain", "icon": "10d"}],
            "main": {"temp": 14.2, "feels_like": 13.5, "pressure": 1009, "humidity": 82},
            "visibility": 8000,
            "wind": {"speed": 5.0, "deg": 180, "gust": 8.0},
            "clouds": {"all": 90},
            "rain": {"1h": 2.3},
            "sys": {"sunrise": 1765190000, "sunset": 1765224000}
        })JSON";

        CurrentWeather cw;
        QDateTime sr, ss;
        QString err;
        QVERIFY2(OpenWeatherMapProvider::parseCurrentJson(curSample, cw, &sr, &ss, err),
                 qPrintable(err));
        QVERIFY(cw.valid);
        QCOMPARE(cw.wmoCode, 63);
        QCOMPARE(cw.windSpeedKmh, 18.0);
        QCOMPARE(cw.conditionText, QStringLiteral("Moderate rain"));
        QVERIFY(sr.isValid());
        QVERIFY(ss.isValid());

        // Also test 5-day/3-hour OWM forecast parsing (feelsLikeC, windGustsKmh, pressureHpa, snow)
        const QByteArray fcSample = R"JSON({
            "list": [
                {
                    "dt": 1765200000,
                    "main": {"temp": -1.5, "feels_like": -6.2, "temp_min": -2.0, "temp_max": -1.0, "pressure": 1004},
                    "weather": [{"id": 600, "description": "light snow", "icon": "13d"}],
                    "clouds": {"all": 95},
                    "wind": {"speed": 6.0, "deg": 200, "gust": 10.0},
                    "pop": 0.65,
                    "snow": {"3h": 1.8}
                }
            ]
        })JSON";
        QVector<HourlyForecast> owmHourly;
        QVector<DailyForecast> owmDaily;
        QVERIFY2(OpenWeatherMapProvider::parseForecastJson(fcSample, owmHourly, owmDaily, err),
                 qPrintable(err));
        QCOMPARE(owmHourly.size(), 1);
        QCOMPARE(owmHourly.first().feelsLikeC, -6.2);
        QCOMPARE(owmHourly.first().windGustsKmh, 36.0);
        QCOMPARE(owmHourly.first().pressureHpa, 1004.0);
        QCOMPARE(owmHourly.first().precipitationProb, 65);
        QCOMPARE(owmHourly.first().precipitationMm, 1.8);
        QCOMPARE(owmDaily.size(), 1);
    }

    void testGeocodingParsing()
    {
        const QByteArray sample = R"JSON({
            "results": [
                {
                    "id": 2643743,
                    "name": "London",
                    "admin1": "England",
                    "country": "United Kingdom",
                    "country_code": "GB",
                    "latitude": 51.50853,
                    "longitude": -0.12574,
                    "timezone": "Europe/London"
                }
            ]
        })JSON";

        QString err;
        const auto results = GeocodingService::parseOpenMeteoGeocodingJson(sample, &err);
        QVERIFY(err.isEmpty());
        QCOMPARE(results.size(), 1);
        QCOMPARE(results.first().name, QStringLiteral("London"));
        QCOMPARE(results.first().displayName(), QStringLiteral("London, England, GB"));
    }

    void testWeatherUtilsUnits()
    {
        QVERIFY(std::abs(WeatherUtils::celsiusToFahrenheit(0.0) - 32.0) < 1e-6);
        QVERIFY(std::abs(WeatherUtils::celsiusToFahrenheit(100.0) - 212.0) < 1e-6);
        QCOMPARE(WeatherUtils::windCompassDirection(0), QStringLiteral("N"));
        QCOMPARE(WeatherUtils::windCompassDirection(90), QStringLiteral("E"));
        QCOMPARE(WeatherUtils::windCompassDirection(225), QStringLiteral("SW"));

        // Moon phase reference epoch (known New Moon: 2000-01-06 18:14 UTC)
        const QDateTime newMoon(QDate(2000, 1, 6), QTime(18, 14), QTimeZone::utc());
        QCOMPARE(WeatherUtils::moonPhaseName(newMoon), QStringLiteral("New Moon"));
        QCOMPARE(WeatherUtils::moonIlluminationPercent(newMoon), 0);
        // Half a synodic month later (~14.765 days) -> Full Moon
        const QDateTime fullMoon = newMoon.addSecs(qRound64(14.765 * 86400.0));
        QCOMPARE(WeatherUtils::moonPhaseName(fullMoon), QStringLiteral("Full Moon"));
        QVERIFY(WeatherUtils::moonIlluminationPercent(fullMoon) >= 99);

        // US EPA AQI categories
        QCOMPARE(WeatherUtils::aqiCategory(25), QStringLiteral("Good"));
        QCOMPARE(WeatherUtils::aqiCategory(75), QStringLiteral("Moderate"));
        QCOMPARE(WeatherUtils::aqiCategory(125), QStringLiteral("Unhealthy (Sensitive)"));
        QCOMPARE(WeatherUtils::aqiCategory(175), QStringLiteral("Unhealthy"));
        QCOMPARE(WeatherUtils::aqiCategory(250), QStringLiteral("Very Unhealthy"));
        QCOMPARE(WeatherUtils::aqiCategory(350), QStringLiteral("Hazardous"));
    }

    void testWeatherBundleJsonRoundTrip()
    {
        WeatherBundle orig;
        orig.timezone = QStringLiteral("Europe/Helsinki");
        orig.current.valid = true;
        orig.current.temperatureC = -3.5;
        orig.current.feelsLikeC = -8.0;
        orig.current.humidity = 78;
        orig.current.pressureHpa = 1018.5;
        orig.current.windSpeedKmh = 14.2;
        orig.current.wmoCode = 71;
        orig.current.conditionText = QStringLiteral("Light Snow");
        orig.current.iconName = QStringLiteral("weather-snow-scattered");
        orig.current.isDay = false;
        orig.current.updatedAt = QDateTime(QDate(2026, 12, 9), QTime(17, 30), QTimeZone::utc());
        orig.current.providerName = QStringLiteral("Open-Meteo");

        HourlyForecast h;
        h.timestamp = QDateTime(QDate(2026, 12, 9), QTime(18, 0));
        h.temperatureC = -3.0;
        h.precipitationProb = 60;
        h.precipitationMm = 0.8;
        h.wmoCode = 71;
        orig.hourly.append(h);

        DailyForecast d;
        d.date = QDate(2026, 12, 9);
        d.tempMaxC = -1.0;
        d.tempMinC = -6.0;
        d.precipitationProbMax = 75;
        d.precipitationSumMm = 3.4;
        d.windSpeedMaxKmh = 24.0;
        d.uvIndexMax = 0.5;
        d.conditionText = QStringLiteral("Light Snow");
        orig.daily.append(d);

        const WeatherBundle restored = WeatherBundle::fromJson(orig.toJson());
        QVERIFY(restored.current.valid);
        QCOMPARE(restored.timezone, orig.timezone);
        QCOMPARE(restored.current.temperatureC, orig.current.temperatureC);
        QCOMPARE(restored.current.conditionText, orig.current.conditionText);
        QCOMPARE(restored.current.providerName, orig.current.providerName);
        QCOMPARE(restored.hourly.size(), 1);
        QCOMPARE(restored.hourly.first().precipitationProb, 60);
        QCOMPARE(restored.daily.size(), 1);
        QCOMPARE(restored.daily.first().tempMinC, -6.0);
    }

    void testBatchedCitySummariesParsing()
    {
        LocationInfo ny;
        ny.id = QStringLiteral("ny");
        ny.name = QStringLiteral("New York");
        ny.timezone = QStringLiteral("America/New_York");

        LocationInfo hel;
        hel.id = QStringLiteral("hel");
        hel.name = QStringLiteral("Helsinki");
        hel.timezone = QStringLiteral("Europe/Helsinki");

        // Multi-city array response
        const QByteArray multi = R"JSON([
            {"timezone":"America/New_York","current":{"temperature_2m":9.2,"relative_humidity_2m":55,"weather_code":0,"wind_speed_10m":12.0,"is_day":1}},
            {"timezone":"Europe/Helsinki","current":{"temperature_2m":-3.4,"relative_humidity_2m":88,"weather_code":71,"wind_speed_10m":18.5,"is_day":0}}
        ])JSON";
        const auto multiRes = WeatherFormatter::parseBatchedSummariesJson(multi, {ny, hel});
        QCOMPARE(multiRes.size(), 2);
        QVERIFY(multiRes.value(QStringLiteral("ny")).valid);
        QCOMPARE(multiRes.value(QStringLiteral("ny")).temperatureC, 9.2);
        QCOMPARE(multiRes.value(QStringLiteral("hel")).temperatureC, -3.4);
        QCOMPARE(multiRes.value(QStringLiteral("hel")).conditionText, QStringLiteral("Light Snow"));

        // Single-city object response
        const QByteArray single = R"JSON(
            {"timezone":"Europe/Helsinki","current":{"temperature_2m":-2.0,"relative_humidity_2m":80,"weather_code":3,"wind_speed_10m":10.0,"is_day":1}}
        )JSON";
        const auto singleRes = WeatherFormatter::parseBatchedSummariesJson(single, {hel});
        QCOMPARE(singleRes.size(), 1);
        QCOMPARE(singleRes.value(QStringLiteral("hel")).temperatureC, -2.0);
    }

    void testDewPointPrecipTypeAndClockFormat()
    {
        QCOMPARE(WeatherUtils::dewPointComfort(5.0), QStringLiteral("Dry"));
        QCOMPARE(WeatherUtils::dewPointComfort(13.0), QStringLiteral("Comfortable"));
        QCOMPARE(WeatherUtils::dewPointComfort(21.0), QStringLiteral("Muggy"));
        QCOMPARE(WeatherUtils::dewPointComfort(26.0), QStringLiteral("Oppressive"));

        // Temperature- & humidity-aware cold-air comfort labels
        QCOMPARE(WeatherUtils::dewPointComfort(-1.3, -1.0, 98), QStringLiteral("Freezing"));
        QCOMPARE(WeatherUtils::dewPointComfort(-14.0, -10.0, 50), QStringLiteral("Crisp"));
        QCOMPARE(WeatherUtils::dewPointComfort(4.2, 5.0, 95), QStringLiteral("Damp"));
        QCOMPARE(WeatherUtils::dewPointComfort(2.0, 8.0, 65), QStringLiteral("Crisp"));
        QCOMPARE(WeatherUtils::dewPointComfort(-2.0, 8.0, 40), QStringLiteral("Dry"));
        QCOMPARE(WeatherUtils::dewPointComfort(18.0, 24.0, 70), QStringLiteral("Humid"));
        QCOMPARE(WeatherFormatter::dewPointComfortLabel(-1.0, -1.0, 98, false),
                 QStringLiteral("Dew pt -1°C • Freezing"));

        QCOMPARE(WeatherUtils::precipType(73, -2.0), QStringLiteral("snow"));
        QCOMPARE(WeatherUtils::precipType(66, -0.5), QStringLiteral("sleet"));
        QCOMPARE(WeatherUtils::precipType(95, 18.0), QStringLiteral("storm"));
        QCOMPARE(WeatherUtils::precipType(61, 10.0), QStringLiteral("rain"));

        const QDateTime dt(QDate(2026, 12, 9), QTime(15, 5));
        QCOMPARE(WeatherUtils::formatClock(dt, false, true), QStringLiteral("15:05"));
        QCOMPARE(WeatherUtils::formatClock(dt, true, true), QStringLiteral("3:05 PM"));
        QCOMPARE(WeatherUtils::formatClock(dt, false, false), QStringLiteral("15:00"));
        QCOMPARE(WeatherUtils::formatClock(dt, true, false), QStringLiteral("3 PM"));
    }

    void testEcccAlertsAndMultiModelParsing()
    {
        const QByteArray ecccSample = R"JSON({
            "type": "FeatureCollection",
            "features": [{
                "id": "ca-alert-1",
                "properties": {
                    "alert_type": "warning",
                    "alert_name_en": "winter storm warning",
                    "area_name_en": "City of Toronto",
                    "expiration_datetime": "2026-12-10T06:00:00Z",
                    "alert_text_en": "Heavy snow expected."
                }
            }]
        })JSON";
        const QVariantList alerts = AlertService::parseEcccAlertsJson(
            ecccSample, QStringLiteral("Toronto"), false);
        QCOMPARE(alerts.size(), 1);
        const QVariantMap a0 = alerts.first().toMap();
        QCOMPARE(a0.value(QStringLiteral("event")).toString(), QStringLiteral("Winter storm warning"));
        QCOMPARE(a0.value(QStringLiteral("severity")).toString(), QStringLiteral("Severe"));
        QCOMPARE(a0.value(QStringLiteral("source")).toString(), QStringLiteral("Environment Canada"));

        const QByteArray modelSample = R"JSON({
            "hourly": {
                "time": ["2099-12-09T12:00", "2099-12-09T13:00", "2099-12-09T14:00"],
                "temperature_2m_ecmwf_ifs025": [5.0, 6.0, 7.0],
                "precipitation_ecmwf_ifs025": [0.0, 0.5, 1.2],
                "temperature_2m_gfs_seamless": [4.5, 5.5, 6.5],
                "precipitation_gfs_seamless": [0.1, 0.4, 0.9]
            }
        })JSON";
        const QVariantMap mc = WeatherFormatter::parseModelComparisonJson(modelSample, false, false);
        QVERIFY(mc.value(QStringLiteral("valid")).toBool());
        const QVariantList models = mc.value(QStringLiteral("models")).toList();
        QCOMPARE(models.size(), 2);
        QCOMPARE(models.at(0).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("ECMWF"));
        QCOMPARE(models.at(1).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("GFS"));
    }

    void testAstronomyGoldenHourAndStargazing()
    {
        // Mid-latitude equinox: clear New Moon night -> 5 stars Excellent
        const QDateTime newMoonUtc(QDate(2000, 1, 6), QTime(18, 14), QTimeZone::utc());
        const QDateTime sr(QDate(2026, 3, 21), QTime(6, 30));
        const QDateTime ss(QDate(2026, 3, 21), QTime(18, 40));
        const QDateTime tomSr(QDate(2026, 3, 22), QTime(6, 28));
        const QDateTime tomSs(QDate(2026, 3, 22), QTime(18, 41));

        const QVariantMap clearAstro = WeatherUtils::computeAstronomyDetails(
            45.0, sr, ss, tomSr, tomSs, 5, 0, 20.0, newMoonUtc, false,
            QDateTime(QDate(2026, 3, 21), QTime(12, 35)));
        QVERIFY(clearAstro.value(QStringLiteral("valid")).toBool());
        QCOMPARE(clearAstro.value(QStringLiteral("daylightDuration")).toString(), QStringLiteral("12h 10m"));
        QCOMPARE(clearAstro.value(QStringLiteral("daylightDelta")).toString(), QStringLiteral("+3m tomorrow"));
        QCOMPARE(clearAstro.value(QStringLiteral("stargazingStars")).toInt(), 5);
        QCOMPARE(clearAstro.value(QStringLiteral("stargazingRating")).toString(), QStringLiteral("Excellent"));
        QVERIFY(clearAstro.value(QStringLiteral("goldenHourAm")).toString().startsWith(QStringLiteral("06:30")));
        QVERIFY(clearAstro.value(QStringLiteral("goldenHourPm")).toString().endsWith(QStringLiteral("18:40")));
        QVERIFY(clearAstro.value(QStringLiteral("moonPhaseFraction")).toDouble() >= 0.0);
        QVERIFY(clearAstro.value(QStringLiteral("moonPhaseFraction")).toDouble() < 1.0);
        QVERIFY(std::abs(clearAstro.value(QStringLiteral("daylightProgress")).toDouble() - 0.5) < 0.02);
        QVERIFY(clearAstro.value(QStringLiteral("goldenHourFraction")).toDouble() >= 0.05);
        QVERIFY(clearAstro.value(QStringLiteral("goldenHourFraction")).toDouble() <= 0.45);

        // Overcast rainy night -> 1 star Overcast, daylightProgress == -1.0
        const QVariantMap cloudyAstro = WeatherUtils::computeAstronomyDetails(
            45.0, sr, ss, tomSr, tomSs, 100, 80, 4.0, newMoonUtc, true,
            QDateTime(QDate(2026, 3, 21), QTime(22, 0)));
        QCOMPARE(cloudyAstro.value(QStringLiteral("stargazingStars")).toInt(), 1);
        QCOMPARE(cloudyAstro.value(QStringLiteral("stargazingRating")).toString(), QStringLiteral("Overcast"));
        QCOMPARE(cloudyAstro.value(QStringLiteral("daylightProgress")).toDouble(), -1.0);
        QVERIFY(cloudyAstro.value(QStringLiteral("civilDawn")).toString().contains(QStringLiteral("AM")));
        QVERIFY(cloudyAstro.value(QStringLiteral("civilDusk")).toString().contains(QStringLiteral("PM")));
    }

    void testOpenMeteoAirQualityGridParsing()
    {
        // 1x2 grid: point 0 has birch=42.5 max, point 1 has grass=120.0 max
        const QByteArray sample = R"JSON([
            {"hourly":{"time":["2026-05-01T12:00"],"alder_pollen":[5.0],"birch_pollen":[42.5],"grass_pollen":[10.0],"mugwort_pollen":[0.0],"olive_pollen":[null],"ragweed_pollen":[2.0]}},
            {"hourly":{"time":["2026-05-01T12:00"],"alder_pollen":[1.0],"birch_pollen":[12.0],"grass_pollen":[120.0],"mugwort_pollen":[3.0],"olive_pollen":[4.0],"ragweed_pollen":[0.0]}}
        ])JSON";

        QVariantMap grid;
        QString err;
        QVERIFY2(OpenMeteoProvider::parseAirQualityGridJson(sample, 50.0, 48.0, 4.0, 2.0, 1, 2, grid, err),
                 qPrintable(err));
        const QVariantList frames = grid.value(QStringLiteral("frames")).toList();
        QCOMPARE(frames.size(), 1);
        const QVariantList pollen = frames.first().toMap().value(QStringLiteral("pollen")).toList();
        QCOMPARE(pollen.size(), 2);
        QVERIFY(std::abs(pollen.at(0).toDouble() - 42.5) < 1e-4);
        QVERIFY(std::abs(pollen.at(1).toDouble() - 120.0) < 1e-4);
    }

    void testNwsAlertsParsing()
    {
        const QByteArray sample = R"JSON({
            "features": [{
                "id": "urn:oid:2.49.0.1.840.0.test-nws-1",
                "properties": {
                    "event": "Severe Thunderstorm Warning",
                    "severity": "Severe",
                    "headline": "Severe Thunderstorm Warning issued for Manhattan",
                    "description": "60 mph wind gusts and quarter size hail.",
                    "instruction": "Move to an interior room.",
                    "areaDesc": "New York County",
                    "expires": "2026-12-10T20:00:00Z"
                }
            }]
        })JSON";

        const QVariantList alerts = AlertService::parseNwsAlertsJson(sample);
        QCOMPARE(alerts.size(), 1);
        const QVariantMap a0 = alerts.first().toMap();
        QCOMPARE(a0.value(QStringLiteral("event")).toString(), QStringLiteral("Severe Thunderstorm Warning"));
        QCOMPARE(a0.value(QStringLiteral("severity")).toString(), QStringLiteral("Severe"));
        QCOMPARE(a0.value(QStringLiteral("area")).toString(), QStringLiteral("New York County"));
        QCOMPARE(a0.value(QStringLiteral("source")).toString(), QStringLiteral("NOAA NWS"));
    }

    void testSnapshotStoreRoundTrip()
    {
        const QString locId = QStringLiteral("__plasmacast_unit_test_snapshot__");
        QFile::remove(SnapshotStore::filePathForId(locId));

        WeatherBundle bundle;
        bundle.timezone = QStringLiteral("Europe/Paris");
        bundle.current.valid = true;
        bundle.current.temperatureC = 19.5;
        bundle.current.humidity = 52;
        bundle.current.wmoCode = 1;
        bundle.current.conditionText = QStringLiteral("Mainly Clear");
        bundle.current.iconName = QStringLiteral("weather-few-clouds");
        bundle.current.isDay = true;
        bundle.current.updatedAt = QDateTime(QDate(2026, 12, 12), QTime(10, 0), QTimeZone::utc());

        QVariantMap alert;
        alert[QStringLiteral("id")] = QStringLiteral("a1");
        alert[QStringLiteral("event")] = QStringLiteral("Wind Advisory");
        const QVariantList alerts = {alert};

        SnapshotStore::save(locId, bundle, 38, 7.4, alerts);
        const WeatherSnapshot loaded = SnapshotStore::load(locId);
        QVERIFY(loaded.valid);
        QCOMPARE(loaded.usAqi, 38);
        QVERIFY(std::abs(loaded.pm25 - 7.4) < 1e-4);
        QCOMPARE(loaded.bundle.current.temperatureC, 19.5);
        QCOMPARE(loaded.alerts.size(), 1);

        LocationInfo loc;
        loc.id = locId;
        loc.name = QStringLiteral("Test City");
        const auto summaries = SnapshotStore::loadSavedCitySummaries({loc});
        QVERIFY(summaries.contains(locId));
        QCOMPARE(summaries.value(locId).temperatureC, 19.5);

        QFile::remove(SnapshotStore::filePathForId(locId));
    }

    void testWeatherFormatterUnitsAndTrends()
    {
        QCOMPARE(WeatherFormatter::formatTemp(0.0, false), QStringLiteral("0°C"));
        QCOMPARE(WeatherFormatter::formatTemp(0.0, true), QStringLiteral("32°F"));
        QCOMPARE(WeatherFormatter::formatWind(10.0, false), QStringLiteral("10 km/h"));
        QCOMPARE(WeatherFormatter::formatPressure(1013.2, false), QStringLiteral("1013 hPa"));
        QVERIFY(WeatherFormatter::formatPressure(1013.2, true).contains(QStringLiteral("inHg")));
        QCOMPARE(WeatherFormatter::formatPrecip(2.5, false), QStringLiteral("2.5 mm"));
        QCOMPARE(WeatherFormatter::formatVisibility(12.0, false), QStringLiteral("12.0 km"));

        CurrentWeather cur;
        cur.valid = true;
        cur.pressureHpa = 1012.0;
        QVector<HourlyForecast> hourly(5);
        hourly[0].pressureHpa = 1012.0;
        hourly[3].pressureHpa = 1016.0;
        QVERIFY(WeatherFormatter::pressureTrendLabel(cur, hourly, false).contains(QStringLiteral("Rising")));

        hourly[3].pressureHpa = 1007.0;
        QVERIFY(WeatherFormatter::pressureTrendLabel(cur, hourly, false).contains(QStringLiteral("Falling")));

        hourly[3].pressureHpa = 1012.2;
        QVERIFY(WeatherFormatter::pressureTrendLabel(cur, hourly, false).contains(QStringLiteral("Steady")));
    }

    void testHourlyChartSunriseFallbackAcrossMidnight()
    {
        // Simulates OpenWeatherMap: daily[0] has sunrise/sunset, daily[1] does not
        DailyForecast day0;
        day0.date = QDate(2026, 12, 11);
        day0.sunrise = QDateTime(QDate(2026, 12, 11), QTime(9, 13));
        day0.sunset = QDateTime(QDate(2026, 12, 11), QTime(15, 13));

        DailyForecast day1;
        day1.date = QDate(2026, 12, 12);

        QVector<HourlyForecast> hours;
        auto addHour = [&](const QDate &date, int hour, bool isDay) {
            HourlyForecast h;
            h.timestamp = QDateTime(date, QTime(hour, 0));
            h.isDay = isDay;
            h.temperatureC = -1.0;
            hours.append(h);
        };
        addHour(QDate(2026, 12, 11), 14, true);
        addHour(QDate(2026, 12, 11), 17, false); // sunset transition on day 0
        addHour(QDate(2026, 12, 12), 8, false);
        addHour(QDate(2026, 12, 12), 11, true);  // sunrise transition on day 1

        const QVariantList series = WeatherFormatter::hourlyChartSeries(hours, {day0, day1}, false, false);
        QCOMPARE(series.size(), 4);
        QVERIFY(series.at(1).toMap().value(QStringLiteral("isSunset")).toBool());
        QCOMPARE(series.at(1).toMap().value(QStringLiteral("sunsetLabel")).toString(), QStringLiteral("15:13"));
        QVERIFY(series.at(3).toMap().value(QStringLiteral("isSunrise")).toBool());
        QCOMPARE(series.at(3).toMap().value(QStringLiteral("sunriseLabel")).toString(), QStringLiteral("09:13"));
    }

    void testOpenMeteoSteeringWindGridParsing()
    {
        // 1x2 grid: 700 hPa wind from West (270 deg) at 36 km/h (= 10 m/s) and 72 km/h (= 20 m/s) -> avg +15 m/s East
        const QByteArray sample = R"JSON([
            {"hourly":{"time":["2026-12-12T15:00","2026-12-12T16:00"],"wind_speed_700hPa":[36.0,72.0],"wind_direction_700hPa":[270,270]}},
            {"hourly":{"time":["2026-12-12T15:00","2026-12-12T16:00"],"wind_speed_700hPa":[36.0,36.0],"wind_direction_700hPa":[180,180]}}
        ])JSON";

        QVariantMap grid;
        QString err;
        QVERIFY2(OpenMeteoProvider::parseSteeringWindGridJson(sample, 62.0, 58.0, 28.0, 22.0, 1, 2, grid, err),
                 qPrintable(err));
        const QVariantList frames = grid.value(QStringLiteral("frames")).toList();
        QCOMPARE(frames.size(), 1);
        const QVariantList u = frames.first().toMap().value(QStringLiteral("u")).toList();
        const QVariantList v = frames.first().toMap().value(QStringLiteral("v")).toList();
        QCOMPARE(u.size(), 2);
        QVERIFY(std::abs(u.at(0).toDouble() - 15.0) < 1e-4);
        QVERIFY(std::abs(v.at(0).toDouble()) < 1e-4);
        QVERIFY(std::abs(u.at(1).toDouble()) < 1e-4);
        QVERIFY(std::abs(v.at(1).toDouble() - 10.0) < 1e-4);
    }
};

QTEST_GUILESS_MAIN(TestProviders)
#include "test_providers.moc"
