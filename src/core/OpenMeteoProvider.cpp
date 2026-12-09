#include "OpenMeteoProvider.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace PlasmaCast {

OpenMeteoProvider::OpenMeteoProvider(QNetworkAccessManager *nam, QObject *parent)
    : QObject(parent)
    , m_nam(nam)
{
}

void OpenMeteoProvider::fetchWeather(
    const LocationInfo &location,
    const QString &optionalApiKey,
    std::function<void(const WeatherBundle &, const QString &)> callback)
{
    const QString base = optionalApiKey.trimmed().isEmpty()
        ? QStringLiteral("https://api.open-meteo.com/v1/forecast")
        : QStringLiteral("https://customer-api.open-meteo.com/v1/forecast");

    QUrl url(base);
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("latitude"), QString::number(location.latitude, 'f', 5));
    q.addQueryItem(QStringLiteral("longitude"), QString::number(location.longitude, 'f', 5));
    q.addQueryItem(QStringLiteral("current"),
                   QStringLiteral("temperature_2m,relative_humidity_2m,apparent_temperature,is_day,"
                                  "precipitation,weather_code,cloud_cover,pressure_msl,"
                                  "wind_speed_10m,wind_direction_10m,wind_gusts_10m"));
    q.addQueryItem(QStringLiteral("hourly"),
                   QStringLiteral("temperature_2m,apparent_temperature,relative_humidity_2m,dew_point_2m,"
                                  "precipitation_probability,precipitation,weather_code,"
                                  "cloud_cover,visibility,wind_speed_10m,wind_gusts_10m,wind_direction_10m,"
                                  "pressure_msl,uv_index,is_day"));
    q.addQueryItem(QStringLiteral("daily"),
                   QStringLiteral("weather_code,temperature_2m_max,temperature_2m_min,"
                                  "sunrise,sunset,uv_index_max,precipitation_sum,"
                                  "precipitation_probability_max,wind_speed_10m_max"));
    q.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
    q.addQueryItem(QStringLiteral("forecast_days"), QStringLiteral("10"));
    if (!optionalApiKey.trimmed().isEmpty()) {
        q.addQueryItem(QStringLiteral("apikey"), optionalApiKey.trimmed());
    }
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                     QNetworkRequest::AlwaysNetwork);

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [reply, callback = std::move(callback)]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (httpStatus == 429) {
                callback({}, QStringLiteral("Open-Meteo rate limit reached (HTTP 429). Please wait a moment and try again."));
                return;
            }
            callback({}, reply->errorString());
            return;
        }
        WeatherBundle bundle;
        QString err;
        if (!parseForecastJson(reply->readAll(), bundle, err)) {
            callback({}, err);
            return;
        }
        callback(bundle, {});
    });
}

void OpenMeteoProvider::fetchViewportGrid(
    double north,
    double south,
    double east,
    double west,
    int rows,
    int cols,
    const QString &optionalApiKey,
    std::function<void(const QVariantMap &, const QString &)> callback)
{
    rows = std::clamp(rows, 2, 12);
    cols = std::clamp(cols, 2, 14);

    const double clampedNorth = std::clamp(north, -78.0, 78.0);
    const double clampedSouth = std::clamp(south, -78.0, 78.0);
    const double latTop = std::max(clampedNorth, clampedSouth);
    const double latBot = std::min(clampedNorth, clampedSouth);

    double lonSpan = east - west;
    if (lonSpan <= 0.0) {
        lonSpan += 360.0;
    }
    lonSpan = std::clamp(lonSpan, 0.5, 360.0);
    const double actualWest = (lonSpan >= 359.0) ? -180.0 : west;
    const double actualEast = actualWest + lonSpan;

    QStringList latList;
    QStringList lonList;
    latList.reserve(rows * cols);
    lonList.reserve(rows * cols);

    for (int r = 0; r < rows; ++r) {
        const double v = (rows > 1) ? static_cast<double>(r) / (rows - 1) : 0.5;
        const double lat = latTop - v * (latTop - latBot);
        for (int c = 0; c < cols; ++c) {
            const double u = (cols > 1) ? static_cast<double>(c) / (cols - 1) : 0.5;
            double lon = actualWest + u * lonSpan;
            while (lon > 180.0) {
                lon -= 360.0;
            }
            while (lon < -180.0) {
                lon += 360.0;
            }
            latList << QString::number(lat, 'f', 3);
            lonList << QString::number(lon, 'f', 3);
        }
    }

    const QString base = optionalApiKey.trimmed().isEmpty()
        ? QStringLiteral("https://api.open-meteo.com/v1/forecast")
        : QStringLiteral("https://customer-api.open-meteo.com/v1/forecast");

    QUrl url(base);
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("latitude"), latList.join(QLatin1Char(',')));
    q.addQueryItem(QStringLiteral("longitude"), lonList.join(QLatin1Char(',')));
    q.addQueryItem(QStringLiteral("hourly"),
                   QStringLiteral("temperature_2m,wind_speed_10m,wind_direction_10m,"
                                  "wind_gusts_10m,cloud_cover,precipitation,pressure_msl,"
                                  "relative_humidity_2m,snowfall,uv_index"));
    q.addQueryItem(QStringLiteral("forecast_hours"), QStringLiteral("24"));
    q.addQueryItem(QStringLiteral("timezone"), QStringLiteral("GMT"));
    if (!optionalApiKey.trimmed().isEmpty()) {
        q.addQueryItem(QStringLiteral("apikey"), optionalApiKey.trimmed());
    }
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                     QNetworkRequest::AlwaysNetwork);

    QNetworkReply *reply = m_nam->get(req);
    connect(reply,
            &QNetworkReply::finished,
            this,
            [reply, latTop, latBot, actualEast, actualWest, rows, cols, callback = std::move(callback)]() {
                reply->deleteLater();
                if (reply->error() != QNetworkReply::NoError) {
                    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                    if (httpStatus == 429) {
                        callback({}, QStringLiteral("Open-Meteo grid rate limit reached (HTTP 429). Please wait a moment."));
                        return;
                    }
                    callback({}, reply->errorString());
                    return;
                }
                QVariantMap grid;
                QString err;
                if (!parseGridJson(
                        reply->readAll(), latTop, latBot, actualEast, actualWest, rows, cols, grid, err)) {
                    callback({}, err);
                    return;
                }
                callback(grid, {});
            });
}

void OpenMeteoProvider::fetchAirQualityGrid(
    double north,
    double south,
    double east,
    double west,
    int rows,
    int cols,
    std::function<void(const QVariantMap &, const QString &)> callback)
{
    rows = std::clamp(rows, 2, 9);
    cols = std::clamp(cols, 2, 11);

    const double clampedNorth = std::clamp(north, -78.0, 78.0);
    const double clampedSouth = std::clamp(south, -78.0, 78.0);
    const double latTop = std::max(clampedNorth, clampedSouth);
    const double latBot = std::min(clampedNorth, clampedSouth);

    double lonSpan = east - west;
    if (lonSpan <= 0.0) {
        lonSpan += 360.0;
    }
    lonSpan = std::clamp(lonSpan, 0.5, 360.0);
    const double actualWest = (lonSpan >= 359.0) ? -180.0 : west;
    const double actualEast = actualWest + lonSpan;

    QStringList latList;
    QStringList lonList;
    latList.reserve(rows * cols);
    lonList.reserve(rows * cols);

    for (int r = 0; r < rows; ++r) {
        const double v = (rows > 1) ? static_cast<double>(r) / (rows - 1) : 0.5;
        const double lat = latTop - v * (latTop - latBot);
        for (int c = 0; c < cols; ++c) {
            const double u = (cols > 1) ? static_cast<double>(c) / (cols - 1) : 0.5;
            double lon = actualWest + u * lonSpan;
            while (lon > 180.0) {
                lon -= 360.0;
            }
            while (lon < -180.0) {
                lon += 360.0;
            }
            latList << QString::number(lat, 'f', 3);
            lonList << QString::number(lon, 'f', 3);
        }
    }

    QUrl url(QStringLiteral("https://air-quality-api.open-meteo.com/v1/air-quality"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("latitude"), latList.join(QLatin1Char(',')));
    q.addQueryItem(QStringLiteral("longitude"), lonList.join(QLatin1Char(',')));
    q.addQueryItem(QStringLiteral("hourly"),
                   QStringLiteral("european_aqi,us_aqi,pm2_5,dust,"
                                  "alder_pollen,birch_pollen,grass_pollen,"
                                  "mugwort_pollen,olive_pollen,ragweed_pollen"));
    q.addQueryItem(QStringLiteral("forecast_hours"), QStringLiteral("24"));
    q.addQueryItem(QStringLiteral("timezone"), QStringLiteral("GMT"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                     QNetworkRequest::AlwaysNetwork);

    QNetworkReply *reply = m_nam->get(req);
    connect(reply,
            &QNetworkReply::finished,
            this,
            [reply, latTop, latBot, actualEast, actualWest, rows, cols, callback = std::move(callback)]() {
                reply->deleteLater();
                if (reply->error() != QNetworkReply::NoError) {
                    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                    if (httpStatus == 429) {
                        callback({}, QStringLiteral("Air Quality rate limit reached (HTTP 429). Please wait a moment."));
                        return;
                    }
                    callback({}, reply->errorString());
                    return;
                }
                QVariantMap grid;
                QString err;
                if (!parseAirQualityGridJson(
                        reply->readAll(), latTop, latBot, actualEast, actualWest, rows, cols, grid, err)) {
                    callback({}, err);
                    return;
                }
                callback(grid, {});
            });
}

bool OpenMeteoProvider::parseForecastJson(const QByteArray &data,
                                          WeatherBundle &out,
                                          QString &errorOut)
{
    QJsonParseError jsonErr;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &jsonErr);
    if (jsonErr.error != QJsonParseError::NoError || !doc.isObject()) {
        errorOut = QStringLiteral("Invalid Open-Meteo JSON: %1").arg(jsonErr.errorString());
        return false;
    }

    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("error")).toBool()) {
        errorOut = root.value(QStringLiteral("reason")).toString(
            QStringLiteral("Open-Meteo returned an error"));
        return false;
    }

    out.timezone = root.value(QStringLiteral("timezone")).toString();

    const QJsonObject cur = root.value(QStringLiteral("current")).toObject();
    if (cur.isEmpty()) {
        errorOut = QStringLiteral("Missing current weather block in Open-Meteo response");
        return false;
    }

    CurrentWeather cw;
    cw.valid = true;
    cw.temperatureC = cur.value(QStringLiteral("temperature_2m")).toDouble();
    cw.feelsLikeC = cur.value(QStringLiteral("apparent_temperature")).toDouble(cw.temperatureC);
    cw.humidity = cur.value(QStringLiteral("relative_humidity_2m")).toInt();
    cw.dewPointC = WeatherUtils::computeDewPointC(cw.temperatureC, cw.humidity);
    cw.pressureHpa = cur.value(QStringLiteral("pressure_msl")).toDouble(1013.25);
    cw.windSpeedKmh = cur.value(QStringLiteral("wind_speed_10m")).toDouble();
    cw.windGustsKmh = cur.value(QStringLiteral("wind_gusts_10m")).toDouble(cw.windSpeedKmh);
    cw.windDirectionDeg = cur.value(QStringLiteral("wind_direction_10m")).toInt();
    cw.cloudCover = cur.value(QStringLiteral("cloud_cover")).toInt();
    cw.precipitationMm = cur.value(QStringLiteral("precipitation")).toDouble();
    cw.wmoCode = cur.value(QStringLiteral("weather_code")).toInt();
    cw.isDay = cur.value(QStringLiteral("is_day")).toInt(1) != 0;
    cw.conditionText = WeatherUtils::wmoToDescription(cw.wmoCode);
    cw.iconName = WeatherUtils::wmoToIconName(cw.wmoCode, cw.isDay);
    cw.updatedAt = QDateTime::currentDateTime();
    cw.providerName = QStringLiteral("Open-Meteo");

    const QString curTimeStr = cur.value(QStringLiteral("time")).toString();
    const QDateTime curLocalDt = QDateTime::fromString(curTimeStr, Qt::ISODate);

    // Parse hourly
    const QJsonObject hourly = root.value(QStringLiteral("hourly")).toObject();
    const QJsonArray hTimes = hourly.value(QStringLiteral("time")).toArray();
    const QJsonArray hTemps = hourly.value(QStringLiteral("temperature_2m")).toArray();
    const QJsonArray hFeels = hourly.value(QStringLiteral("apparent_temperature")).toArray();
    const QJsonArray hDew = hourly.value(QStringLiteral("dew_point_2m")).toArray();
    const QJsonArray hProb = hourly.value(QStringLiteral("precipitation_probability")).toArray();
    const QJsonArray hPrecip = hourly.value(QStringLiteral("precipitation")).toArray();
    const QJsonArray hWmo = hourly.value(QStringLiteral("weather_code")).toArray();
    const QJsonArray hCloud = hourly.value(QStringLiteral("cloud_cover")).toArray();
    const QJsonArray hVis = hourly.value(QStringLiteral("visibility")).toArray();
    const QJsonArray hWind = hourly.value(QStringLiteral("wind_speed_10m")).toArray();
    const QJsonArray hGusts = hourly.value(QStringLiteral("wind_gusts_10m")).toArray();
    const QJsonArray hWindDir = hourly.value(QStringLiteral("wind_direction_10m")).toArray();
    const QJsonArray hPress = hourly.value(QStringLiteral("pressure_msl")).toArray();
    const QJsonArray hUv = hourly.value(QStringLiteral("uv_index")).toArray();
    const QJsonArray hIsDay = hourly.value(QStringLiteral("is_day")).toArray();

    int startHourIdx = 0;
    if (curLocalDt.isValid()) {
        for (int i = 0; i < hTimes.size(); ++i) {
            const QDateTime dt = QDateTime::fromString(hTimes.at(i).toString(), Qt::ISODate);
            if (dt.isValid() && dt >= curLocalDt.addSecs(-3599)) {
                startHourIdx = i;
                break;
            }
        }
    }

    if (startHourIdx < hTimes.size()) {
        if (startHourIdx < hUv.size()) {
            cw.uvIndex = hUv.at(startHourIdx).toDouble();
        }
        if (startHourIdx < hVis.size()) {
            cw.visibilityKm = hVis.at(startHourIdx).toDouble(10000.0) / 1000.0;
        }
        if (startHourIdx < hDew.size()) {
            cw.dewPointC = hDew.at(startHourIdx).toDouble(cw.dewPointC);
        }
    }

    out.current = cw;
    out.hourly.clear();
    const int endHourIdx = std::min<int>(static_cast<int>(hTimes.size()), startHourIdx + 48);
    out.hourly.reserve(std::max(0, endHourIdx - startHourIdx));

    for (int i = startHourIdx; i < endHourIdx; ++i) {
        HourlyForecast hf;
        hf.timestamp = QDateTime::fromString(hTimes.at(i).toString(), Qt::ISODate);
        hf.temperatureC = hTemps.at(i).toDouble();
        hf.feelsLikeC = (i < hFeels.size()) ? hFeels.at(i).toDouble(hf.temperatureC) : hf.temperatureC;
        hf.precipitationProb = hProb.at(i).toInt();
        hf.precipitationMm = hPrecip.at(i).toDouble();
        hf.windSpeedKmh = hWind.at(i).toDouble();
        hf.windGustsKmh = (i < hGusts.size()) ? hGusts.at(i).toDouble(hf.windSpeedKmh) : hf.windSpeedKmh;
        hf.windDirectionDeg = hWindDir.at(i).toInt();
        hf.pressureHpa = (i < hPress.size()) ? hPress.at(i).toDouble(cw.pressureHpa) : cw.pressureHpa;
        hf.cloudCover = hCloud.at(i).toInt();
        hf.wmoCode = hWmo.at(i).toInt();
        hf.isDay = (i < hIsDay.size()) ? (hIsDay.at(i).toInt(1) != 0) : true;
        hf.iconName = WeatherUtils::wmoToIconName(hf.wmoCode, hf.isDay);
        out.hourly.append(hf);
    }

    // Parse daily
    const QJsonObject daily = root.value(QStringLiteral("daily")).toObject();
    const QJsonArray dDates = daily.value(QStringLiteral("time")).toArray();
    const QJsonArray dWmo = daily.value(QStringLiteral("weather_code")).toArray();
    const QJsonArray dMax = daily.value(QStringLiteral("temperature_2m_max")).toArray();
    const QJsonArray dMin = daily.value(QStringLiteral("temperature_2m_min")).toArray();
    const QJsonArray dSunrise = daily.value(QStringLiteral("sunrise")).toArray();
    const QJsonArray dSunset = daily.value(QStringLiteral("sunset")).toArray();
    const QJsonArray dUv = daily.value(QStringLiteral("uv_index_max")).toArray();
    const QJsonArray dPrecipSum = daily.value(QStringLiteral("precipitation_sum")).toArray();
    const QJsonArray dPrecipProb = daily.value(QStringLiteral("precipitation_probability_max")).toArray();
    const QJsonArray dWindMax = daily.value(QStringLiteral("wind_speed_10m_max")).toArray();

    out.daily.clear();
    out.daily.reserve(dDates.size());
    for (int i = 0; i < dDates.size(); ++i) {
        DailyForecast df;
        df.date = QDate::fromString(dDates.at(i).toString(), Qt::ISODate);
        df.wmoCode = dWmo.at(i).toInt();
        df.tempMaxC = dMax.at(i).toDouble();
        df.tempMinC = dMin.at(i).toDouble();
        df.sunrise = QDateTime::fromString(dSunrise.at(i).toString(), Qt::ISODate);
        df.sunset = QDateTime::fromString(dSunset.at(i).toString(), Qt::ISODate);
        df.uvIndexMax = dUv.at(i).toDouble();
        df.precipitationSumMm = dPrecipSum.at(i).toDouble();
        df.precipitationProbMax = dPrecipProb.at(i).toInt();
        df.windSpeedMaxKmh = dWindMax.at(i).toDouble();
        df.iconName = WeatherUtils::wmoToIconName(df.wmoCode, true);
        df.conditionText = WeatherUtils::wmoToDescription(df.wmoCode);
        out.daily.append(df);
    }

    return true;
}

bool OpenMeteoProvider::parseGridJson(const QByteArray &data,
                                      double north,
                                      double south,
                                      double east,
                                      double west,
                                      int rows,
                                      int cols,
                                      QVariantMap &out,
                                      QString &errorOut)
{
    QJsonParseError jsonErr;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &jsonErr);
    if (jsonErr.error != QJsonParseError::NoError) {
        errorOut = QStringLiteral("Invalid Open-Meteo grid JSON: %1").arg(jsonErr.errorString());
        return false;
    }

    QJsonArray pointArray;
    if (doc.isArray()) {
        pointArray = doc.array();
    } else if (doc.isObject()) {
        const QJsonObject obj = doc.object();
        if (obj.value(QStringLiteral("error")).toBool()) {
            errorOut = obj.value(QStringLiteral("reason")).toString(QStringLiteral("Grid API error"));
            return false;
        }
        pointArray.append(obj);
    } else {
        errorOut = QStringLiteral("Unexpected Open-Meteo grid payload");
        return false;
    }

    const int expectedPoints = rows * cols;
    if (pointArray.size() < expectedPoints) {
        errorOut = QStringLiteral("Incomplete grid payload: expected %1 points, got %2")
                       .arg(expectedPoints)
                       .arg(pointArray.size());
        return false;
    }

    const QJsonObject firstHourly = pointArray.at(0).toObject().value(QStringLiteral("hourly")).toObject();
    const QJsonArray timeArr = firstHourly.value(QStringLiteral("time")).toArray();
    const int frameCount = std::min<int>(static_cast<int>(timeArr.size()), 24);
    if (frameCount == 0) {
        errorOut = QStringLiteral("Empty hourly timestamps in grid response");
        return false;
    }

    QVariantList timestamps;
    timestamps.reserve(frameCount);
    for (int f = 0; f < frameCount; ++f) {
        timestamps.append(timeArr.at(f).toString());
    }

    QVariantList frames;
    frames.reserve(frameCount);

    for (int f = 0; f < frameCount; ++f) {
        QVariantList uVec;
        QVariantList vVec;
        QVariantList gusts;
        QVariantList temps;
        QVariantList clouds;
        QVariantList precips;
        QVariantList pressures;
        QVariantList humidities;
        QVariantList snowfalls;
        QVariantList uvIndices;
        uVec.reserve(expectedPoints);
        vVec.reserve(expectedPoints);
        gusts.reserve(expectedPoints);
        temps.reserve(expectedPoints);
        clouds.reserve(expectedPoints);
        precips.reserve(expectedPoints);
        pressures.reserve(expectedPoints);
        humidities.reserve(expectedPoints);
        snowfalls.reserve(expectedPoints);
        uvIndices.reserve(expectedPoints);

        for (int p = 0; p < expectedPoints; ++p) {
            const QJsonObject h = pointArray.at(p).toObject().value(QStringLiteral("hourly")).toObject();
            const double speedKmh = h.value(QStringLiteral("wind_speed_10m")).toArray().at(f).toDouble();
            const double dirDeg = h.value(QStringLiteral("wind_direction_10m")).toArray().at(f).toDouble();
            // Meteorological direction is where wind comes FROM; particle flow vector points TO.
            const double rad = qDegreesToRadians(dirDeg);
            const double speedMs = speedKmh / 3.6;
            const double u = -speedMs * std::sin(rad); // Eastward component (+X)
            const double v = -speedMs * std::cos(rad); // Northward component (+Y)

            uVec.append(u);
            vVec.append(v);
            gusts.append(h.value(QStringLiteral("wind_gusts_10m")).toArray().at(f).toDouble(speedKmh));
            temps.append(h.value(QStringLiteral("temperature_2m")).toArray().at(f).toDouble());
            clouds.append(h.value(QStringLiteral("cloud_cover")).toArray().at(f).toDouble());
            precips.append(h.value(QStringLiteral("precipitation")).toArray().at(f).toDouble());
            pressures.append(h.value(QStringLiteral("pressure_msl")).toArray().at(f).toDouble(1013.25));
            humidities.append(h.value(QStringLiteral("relative_humidity_2m")).toArray().at(f).toDouble());
            snowfalls.append(h.value(QStringLiteral("snowfall")).toArray().at(f).toDouble());
            uvIndices.append(h.value(QStringLiteral("uv_index")).toArray().at(f).toDouble());
        }

        frames.append(QVariantMap{
            {QStringLiteral("time"), timeArr.at(f).toString()},
            {QStringLiteral("u"), uVec},
            {QStringLiteral("v"), vVec},
            {QStringLiteral("gustKmh"), gusts},
            {QStringLiteral("tempC"), temps},
            {QStringLiteral("cloud"), clouds},
            {QStringLiteral("precip"), precips},
            {QStringLiteral("pressure"), pressures},
            {QStringLiteral("humidity"), humidities},
            {QStringLiteral("snowfall"), snowfalls},
            {QStringLiteral("uv"), uvIndices},
        });
    }

    double lonSpan = east - west;
    if (lonSpan <= 0.0) {
        lonSpan += 360.0;
    }

    out = QVariantMap{
        {QStringLiteral("rows"), rows},
        {QStringLiteral("cols"), cols},
        {QStringLiteral("north"), north},
        {QStringLiteral("south"), south},
        {QStringLiteral("east"), east},
        {QStringLiteral("west"), west},
        {QStringLiteral("lonSpan"), lonSpan},
        {QStringLiteral("timestamps"), timestamps},
        {QStringLiteral("frames"), frames},
    };
    return true;
}

bool OpenMeteoProvider::parseAirQualityGridJson(const QByteArray &data,
                                                double north,
                                                double south,
                                                double east,
                                                double west,
                                                int rows,
                                                int cols,
                                                QVariantMap &out,
                                                QString &errorOut)
{
    QJsonParseError jsonErr;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &jsonErr);
    if (jsonErr.error != QJsonParseError::NoError) {
        errorOut = QStringLiteral("Invalid Air Quality grid JSON: %1").arg(jsonErr.errorString());
        return false;
    }

    QJsonArray pointArray;
    if (doc.isArray()) {
        pointArray = doc.array();
    } else if (doc.isObject()) {
        const QJsonObject obj = doc.object();
        if (obj.value(QStringLiteral("error")).toBool()) {
            errorOut = obj.value(QStringLiteral("reason")).toString(QStringLiteral("Air Quality API error"));
            return false;
        }
        pointArray.append(obj);
    } else {
        errorOut = QStringLiteral("Unexpected Air Quality grid payload");
        return false;
    }

    const int expectedPoints = rows * cols;
    if (pointArray.size() < expectedPoints) {
        errorOut = QStringLiteral("Incomplete AQ grid payload");
        return false;
    }

    const QJsonObject firstHourly = pointArray.at(0).toObject().value(QStringLiteral("hourly")).toObject();
    const QJsonArray timeArr = firstHourly.value(QStringLiteral("time")).toArray();
    const int frameCount = std::min<int>(static_cast<int>(timeArr.size()), 24);
    if (frameCount == 0) {
        errorOut = QStringLiteral("Empty AQ timestamps");
        return false;
    }

    QVariantList timestamps;
    timestamps.reserve(frameCount);
    for (int f = 0; f < frameCount; ++f) {
        timestamps.append(timeArr.at(f).toString());
    }

    static const QStringList pollenKeys = {
        QStringLiteral("alder_pollen"),
        QStringLiteral("birch_pollen"),
        QStringLiteral("grass_pollen"),
        QStringLiteral("mugwort_pollen"),
        QStringLiteral("olive_pollen"),
        QStringLiteral("ragweed_pollen"),
    };

    QVariantList frames;
    frames.reserve(frameCount);

    for (int f = 0; f < frameCount; ++f) {
        QVariantList aqiList;
        QVariantList dustList;
        QVariantList pollenList;
        aqiList.reserve(expectedPoints);
        dustList.reserve(expectedPoints);
        pollenList.reserve(expectedPoints);

        for (int p = 0; p < expectedPoints; ++p) {
            const QJsonObject h = pointArray.at(p).toObject().value(QStringLiteral("hourly")).toObject();
            aqiList.append(h.value(QStringLiteral("european_aqi")).toArray().at(f).toDouble(0.0));
            dustList.append(h.value(QStringLiteral("dust")).toArray().at(f).toDouble(0.0));

            double maxPollen = 0.0;
            for (const QString &k : pollenKeys) {
                const QJsonValue v = h.value(k).toArray().at(f);
                if (!v.isNull() && !v.isUndefined()) {
                    maxPollen = std::max(maxPollen, v.toDouble(0.0));
                }
            }
            pollenList.append(maxPollen);
        }

        frames.append(QVariantMap{
            {QStringLiteral("time"), timeArr.at(f).toString()},
            {QStringLiteral("aqi"), aqiList},
            {QStringLiteral("dust"), dustList},
            {QStringLiteral("pollen"), pollenList},
        });
    }

    double lonSpan = east - west;
    if (lonSpan <= 0.0) {
        lonSpan += 360.0;
    }

    out = QVariantMap{
        {QStringLiteral("rows"), rows},
        {QStringLiteral("cols"), cols},
        {QStringLiteral("north"), north},
        {QStringLiteral("south"), south},
        {QStringLiteral("east"), east},
        {QStringLiteral("west"), west},
        {QStringLiteral("lonSpan"), lonSpan},
        {QStringLiteral("timestamps"), timestamps},
        {QStringLiteral("frames"), frames},
    };
    return true;
}

} // namespace PlasmaCast
