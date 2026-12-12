#include "OpenMeteoProvider.h"
#include "HttpUtils.h"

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

    QNetworkReply *reply = m_nam->get(HttpUtils::makeRequest(url, true));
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

namespace {

struct GridBounds {
    double latTop = 0.0;
    double latBot = 0.0;
    double actualWest = 0.0;
    double actualEast = 0.0;
    QString latParam;
    QString lonParam;
};

GridBounds buildGridCoordinates(double north, double south, double east, double west, int rows, int cols)
{
    GridBounds b;
    const double clampedNorth = std::clamp(north, -78.0, 78.0);
    const double clampedSouth = std::clamp(south, -78.0, 78.0);
    b.latTop = std::max(clampedNorth, clampedSouth);
    b.latBot = std::min(clampedNorth, clampedSouth);

    double lonSpan = east - west;
    if (lonSpan <= 0.0) {
        lonSpan += 360.0;
    }
    lonSpan = std::clamp(lonSpan, 0.5, 360.0);
    b.actualWest = (lonSpan >= 359.0) ? -180.0 : west;
    b.actualEast = b.actualWest + lonSpan;

    QStringList latList;
    QStringList lonList;
    latList.reserve(rows * cols);
    lonList.reserve(rows * cols);

    for (int r = 0; r < rows; ++r) {
        const double v = (rows > 1) ? static_cast<double>(r) / (rows - 1) : 0.5;
        const double lat = b.latTop - v * (b.latTop - b.latBot);
        for (int c = 0; c < cols; ++c) {
            const double u = (cols > 1) ? static_cast<double>(c) / (cols - 1) : 0.5;
            double lon = b.actualWest + u * lonSpan;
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

    b.latParam = latList.join(QLatin1Char(','));
    b.lonParam = lonList.join(QLatin1Char(','));
    return b;
}

bool extractGridPayload(const QByteArray &data,
                        int rows,
                        int cols,
                        const QString &label,
                        QJsonArray &pointArrayOut,
                        QJsonArray &timeArrOut,
                        QVariantList &timestampsOut,
                        QString &errorOut)
{
    QJsonParseError jsonErr;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &jsonErr);
    if (jsonErr.error != QJsonParseError::NoError) {
        errorOut = QStringLiteral("Invalid %1 JSON: %2").arg(label, jsonErr.errorString());
        return false;
    }

    if (doc.isArray()) {
        pointArrayOut = doc.array();
    } else if (doc.isObject()) {
        const QJsonObject obj = doc.object();
        if (obj.value(QStringLiteral("error")).toBool()) {
            errorOut = obj.value(QStringLiteral("reason")).toString(label + QStringLiteral(" API error"));
            return false;
        }
        pointArrayOut.append(obj);
    } else {
        errorOut = QStringLiteral("Unexpected %1 payload").arg(label);
        return false;
    }

    const int expectedPoints = rows * cols;
    if (pointArrayOut.size() < expectedPoints) {
        errorOut = QStringLiteral("Incomplete %1 payload: expected %2 points, got %3")
                       .arg(label)
                       .arg(expectedPoints)
                       .arg(pointArrayOut.size());
        return false;
    }

    const QJsonObject firstHourly = pointArrayOut.at(0).toObject().value(QStringLiteral("hourly")).toObject();
    timeArrOut = firstHourly.value(QStringLiteral("time")).toArray();
    const int frameCount = std::min<int>(static_cast<int>(timeArrOut.size()), 24);
    if (frameCount == 0) {
        errorOut = QStringLiteral("Empty hourly timestamps in %1 response").arg(label);
        return false;
    }

    timestampsOut.reserve(frameCount);
    for (int f = 0; f < frameCount; ++f) {
        timestampsOut.append(timeArrOut.at(f).toString());
    }
    return true;
}

QVariantMap assembleGridResult(double north,
                               double south,
                               double east,
                               double west,
                               int rows,
                               int cols,
                               const QVariantList &timestamps,
                               const QVariantList &frames)
{
    double lonSpan = east - west;
    if (lonSpan <= 0.0) {
        lonSpan += 360.0;
    }
    return QVariantMap{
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
}

} // namespace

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
    const GridBounds b = buildGridCoordinates(north, south, east, west, rows, cols);

    const QString base = optionalApiKey.trimmed().isEmpty()
        ? QStringLiteral("https://api.open-meteo.com/v1/forecast")
        : QStringLiteral("https://customer-api.open-meteo.com/v1/forecast");

    QUrl url(base);
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("latitude"), b.latParam);
    q.addQueryItem(QStringLiteral("longitude"), b.lonParam);
    // Only wind streamlines use weatherGrid (other layers use GeoMet GDPS / OWM tiles)
    q.addQueryItem(QStringLiteral("hourly"), QStringLiteral("wind_speed_10m,wind_direction_10m"));
    q.addQueryItem(QStringLiteral("forecast_hours"), QStringLiteral("24"));
    q.addQueryItem(QStringLiteral("timezone"), QStringLiteral("GMT"));
    if (!optionalApiKey.trimmed().isEmpty()) {
        q.addQueryItem(QStringLiteral("apikey"), optionalApiKey.trimmed());
    }
    url.setQuery(q);

    QNetworkReply *reply = m_nam->get(HttpUtils::makeRequest(url, true));
    connect(reply,
            &QNetworkReply::finished,
            this,
            [reply, b, rows, cols, callback = std::move(callback)]() {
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
                        reply->readAll(), b.latTop, b.latBot, b.actualEast, b.actualWest, rows, cols, grid, err)) {
                    callback({}, err);
                    return;
                }
                callback(grid, {});
            });
}

void OpenMeteoProvider::fetchSteeringWindGrid(
    double north,
    double south,
    double east,
    double west,
    int rows,
    int cols,
    const QString &optionalApiKey,
    std::function<void(const QVariantMap &, const QString &)> callback)
{
    rows = std::clamp(rows, 2, 7);
    cols = std::clamp(cols, 2, 7);
    const GridBounds b = buildGridCoordinates(north, south, east, west, rows, cols);

    const QString base = optionalApiKey.trimmed().isEmpty()
        ? QStringLiteral("https://api.open-meteo.com/v1/forecast")
        : QStringLiteral("https://customer-api.open-meteo.com/v1/forecast");

    QUrl url(base);
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("latitude"), b.latParam);
    q.addQueryItem(QStringLiteral("longitude"), b.lonParam);
    q.addQueryItem(QStringLiteral("hourly"), QStringLiteral("wind_speed_700hPa,wind_direction_700hPa"));
    q.addQueryItem(QStringLiteral("forecast_hours"), QStringLiteral("3"));
    q.addQueryItem(QStringLiteral("timezone"), QStringLiteral("GMT"));
    if (!optionalApiKey.trimmed().isEmpty()) {
        q.addQueryItem(QStringLiteral("apikey"), optionalApiKey.trimmed());
    }
    url.setQuery(q);

    QNetworkReply *reply = m_nam->get(HttpUtils::makeRequest(url, true));
    connect(reply,
            &QNetworkReply::finished,
            this,
            [reply, b, rows, cols, callback = std::move(callback)]() {
                reply->deleteLater();
                if (reply->error() != QNetworkReply::NoError) {
                    callback({}, reply->errorString());
                    return;
                }
                QVariantMap grid;
                QString err;
                if (!parseSteeringWindGridJson(
                        reply->readAll(), b.latTop, b.latBot, b.actualEast, b.actualWest, rows, cols, grid, err)) {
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
    const GridBounds b = buildGridCoordinates(north, south, east, west, rows, cols);

    QUrl url(QStringLiteral("https://air-quality-api.open-meteo.com/v1/air-quality"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("latitude"), b.latParam);
    q.addQueryItem(QStringLiteral("longitude"), b.lonParam);
    // Only European Pollen uses aqGrid (AQI uses WAQI tiles; Dust uses EUMETSAT/NASA GIBS tiles)
    q.addQueryItem(QStringLiteral("hourly"),
                   QStringLiteral("alder_pollen,birch_pollen,grass_pollen,"
                                  "mugwort_pollen,olive_pollen,ragweed_pollen"));
    q.addQueryItem(QStringLiteral("forecast_hours"), QStringLiteral("24"));
    q.addQueryItem(QStringLiteral("timezone"), QStringLiteral("GMT"));
    url.setQuery(q);

    QNetworkReply *reply = m_nam->get(HttpUtils::makeRequest(url, true));
    connect(reply,
            &QNetworkReply::finished,
            this,
            [reply, b, rows, cols, callback = std::move(callback)]() {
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
                        reply->readAll(), b.latTop, b.latBot, b.actualEast, b.actualWest, rows, cols, grid, err)) {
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
    QJsonArray pointArray;
    QJsonArray timeArr;
    QVariantList timestamps;
    if (!extractGridPayload(data, rows, cols, QStringLiteral("Open-Meteo grid"), pointArray, timeArr, timestamps, errorOut)) {
        return false;
    }

    const int expectedPoints = rows * cols;
    const int frameCount = static_cast<int>(timestamps.size());
    QVariantList frames;
    frames.reserve(frameCount);

    for (int f = 0; f < frameCount; ++f) {
        QVariantList uVec;
        QVariantList vVec;
        uVec.reserve(expectedPoints);
        vVec.reserve(expectedPoints);

        for (int p = 0; p < expectedPoints; ++p) {
            const QJsonObject h = pointArray.at(p).toObject().value(QStringLiteral("hourly")).toObject();
            const double speedKmh = h.value(QStringLiteral("wind_speed_10m")).toArray().at(f).toDouble();
            const double dirDeg = h.value(QStringLiteral("wind_direction_10m")).toArray().at(f).toDouble();
            // Meteorological direction is where wind comes FROM; particle flow vector points TO.
            const double rad = qDegreesToRadians(dirDeg);
            const double speedMs = speedKmh / 3.6;
            uVec.append(-speedMs * std::sin(rad)); // Eastward component (+X)
            vVec.append(-speedMs * std::cos(rad)); // Northward component (+Y)
        }

        frames.append(QVariantMap{
            {QStringLiteral("time"), timeArr.at(f).toString()},
            {QStringLiteral("u"), uVec},
            {QStringLiteral("v"), vVec},
        });
    }

    out = assembleGridResult(north, south, east, west, rows, cols, timestamps, frames);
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
    QJsonArray pointArray;
    QJsonArray timeArr;
    QVariantList timestamps;
    if (!extractGridPayload(data, rows, cols, QStringLiteral("Air Quality grid"), pointArray, timeArr, timestamps, errorOut)) {
        return false;
    }

    static const QStringList pollenKeys = {
        QStringLiteral("alder_pollen"),
        QStringLiteral("birch_pollen"),
        QStringLiteral("grass_pollen"),
        QStringLiteral("mugwort_pollen"),
        QStringLiteral("olive_pollen"),
        QStringLiteral("ragweed_pollen"),
    };

    const int expectedPoints = rows * cols;
    const int frameCount = static_cast<int>(timestamps.size());
    QVariantList frames;
    frames.reserve(frameCount);

    for (int f = 0; f < frameCount; ++f) {
        QVariantList pollenList;
        pollenList.reserve(expectedPoints);

        for (int p = 0; p < expectedPoints; ++p) {
            const QJsonObject h = pointArray.at(p).toObject().value(QStringLiteral("hourly")).toObject();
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
            {QStringLiteral("pollen"), pollenList},
        });
    }

    out = assembleGridResult(north, south, east, west, rows, cols, timestamps, frames);
    return true;
}

bool OpenMeteoProvider::parseSteeringWindGridJson(const QByteArray &data,
                                                  double north,
                                                  double south,
                                                  double east,
                                                  double west,
                                                  int rows,
                                                  int cols,
                                                  QVariantMap &out,
                                                  QString &errorOut)
{
    QJsonArray pointArray;
    QJsonArray timeArr;
    QVariantList timestamps;
    if (!extractGridPayload(data, rows, cols, QStringLiteral("700 hPa steering grid"), pointArray, timeArr, timestamps, errorOut)) {
        return false;
    }

    const int expectedPoints = rows * cols;
    const int hours = std::min<int>(static_cast<int>(timestamps.size()), 3);
    QVariantList uVec;
    QVariantList vVec;
    uVec.reserve(expectedPoints);
    vVec.reserve(expectedPoints);

    for (int p = 0; p < expectedPoints; ++p) {
        const QJsonObject h = pointArray.at(p).toObject().value(QStringLiteral("hourly")).toObject();
        const QJsonArray spdArr = h.value(QStringLiteral("wind_speed_700hPa")).toArray();
        const QJsonArray dirArr = h.value(QStringLiteral("wind_direction_700hPa")).toArray();
        double uSum = 0.0;
        double vSum = 0.0;
        int validCnt = 0;
        for (int f = 0; f < hours && f < spdArr.size() && f < dirArr.size(); ++f) {
            if (spdArr.at(f).isNull() || dirArr.at(f).isNull()) {
                continue;
            }
            const double speedMs = spdArr.at(f).toDouble() / 3.6;
            const double rad = qDegreesToRadians(dirArr.at(f).toDouble());
            uSum += -speedMs * std::sin(rad); // Eastward (+X)
            vSum += -speedMs * std::cos(rad); // Northward (+Y)
            ++validCnt;
        }
        uVec.append(validCnt > 0 ? (uSum / validCnt) : 0.0);
        vVec.append(validCnt > 0 ? (vSum / validCnt) : 0.0);
    }

    QVariantList frames;
    frames.append(QVariantMap{
        {QStringLiteral("time"), timeArr.at(0).toString()},
        {QStringLiteral("u"), uVec},
        {QStringLiteral("v"), vVec},
    });
    out = assembleGridResult(north, south, east, west, rows, cols, timestamps, frames);
    return true;
}

} // namespace PlasmaCast
