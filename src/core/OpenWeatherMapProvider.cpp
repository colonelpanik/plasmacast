#include "OpenWeatherMapProvider.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimeZone>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>
#include <memory>

namespace PlasmaCast {

OpenWeatherMapProvider::OpenWeatherMapProvider(QNetworkAccessManager *nam, QObject *parent)
    : QObject(parent)
    , m_nam(nam)
{
}

void OpenWeatherMapProvider::fetchWeather(
    const LocationInfo &location,
    const QString &apiKey,
    std::function<void(const WeatherBundle &, const QString &)> callback)
{
    const QString key = apiKey.trimmed();
    if (key.isEmpty()) {
        callback({}, QStringLiteral("OpenWeatherMap API key is required. Configure one in Settings or switch to Open-Meteo (free, no key needed)."));
        return;
    }

    auto state = std::make_shared<WeatherBundle>();
    auto pending = std::make_shared<int>(2);
    auto failed = std::make_shared<bool>(false);
    auto sunrise = std::make_shared<QDateTime>();
    auto sunset = std::make_shared<QDateTime>();

    auto completeOne = [state, pending, failed, sunrise, sunset, callback](const QString &err) {
        if (*failed) {
            return;
        }
        if (!err.isEmpty()) {
            *failed = true;
            callback({}, err);
            return;
        }
        if (--(*pending) == 0) {
            if (!state->daily.isEmpty()) {
                if (sunrise->isValid()) {
                    state->daily[0].sunrise = *sunrise;
                }
                if (sunset->isValid()) {
                    state->daily[0].sunset = *sunset;
                }
            }
            callback(*state, {});
        }
    };

    QUrl curUrl(QStringLiteral("https://api.openweathermap.org/data/2.5/weather"));
    QUrlQuery curQ;
    curQ.addQueryItem(QStringLiteral("lat"), QString::number(location.latitude, 'f', 5));
    curQ.addQueryItem(QStringLiteral("lon"), QString::number(location.longitude, 'f', 5));
    curQ.addQueryItem(QStringLiteral("units"), QStringLiteral("metric"));
    curQ.addQueryItem(QStringLiteral("appid"), key);
    curUrl.setQuery(curQ);

    QNetworkRequest curReq(curUrl);
    curReq.setHeader(QNetworkRequest::UserAgentHeader,
                     QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
    QNetworkReply *curReply = m_nam->get(curReq);
    connect(curReply, &QNetworkReply::finished, this, [curReply, state, sunrise, sunset, completeOne]() {
        curReply->deleteLater();
        if (curReply->error() != QNetworkReply::NoError) {
            const int httpCode = curReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (httpCode == 401) {
                completeOne(QStringLiteral(
                    "OpenWeatherMap API key rejected (HTTP 401 — newly created keys can take up to 2 hours to activate)."));
                return;
            }
            completeOne(QStringLiteral("OpenWeatherMap error: %1").arg(curReply->errorString()));
            return;
        }
        QString err;
        if (!parseCurrentJson(curReply->readAll(), state->current, sunrise.get(), sunset.get(), err)) {
            completeOne(err);
            return;
        }
        completeOne({});
    });

    QUrl fcUrl(QStringLiteral("https://api.openweathermap.org/data/2.5/forecast"));
    fcUrl.setQuery(curQ);
    QNetworkRequest fcReq(fcUrl);
    fcReq.setHeader(QNetworkRequest::UserAgentHeader,
                    QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
    QNetworkReply *fcReply = m_nam->get(fcReq);
    connect(fcReply, &QNetworkReply::finished, this, [fcReply, state, completeOne]() {
        fcReply->deleteLater();
        if (fcReply->error() != QNetworkReply::NoError) {
            const int httpCode = fcReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (httpCode == 401) {
                completeOne(QStringLiteral(
                    "OpenWeatherMap API key rejected (HTTP 401 — newly created keys can take up to 2 hours to activate)."));
                return;
            }
            completeOne(QStringLiteral("OpenWeatherMap forecast error: %1").arg(fcReply->errorString()));
            return;
        }
        QString err;
        if (!parseForecastJson(fcReply->readAll(), state->hourly, state->daily, err)) {
            completeOne(err);
            return;
        }
        completeOne({});
    });
}

void OpenWeatherMapProvider::testApiKey(
    const QString &apiKey,
    std::function<void(bool ok, const QString &message)> callback)
{
    const QString key = apiKey.trimmed();
    if (key.isEmpty()) {
        callback(false, QStringLiteral("Please enter an API key first."));
        return;
    }

    QUrl url(QStringLiteral("https://api.openweathermap.org/data/2.5/weather"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("lat"), QStringLiteral("51.5074"));
    q.addQueryItem(QStringLiteral("lon"), QStringLiteral("-0.1278"));
    q.addQueryItem(QStringLiteral("units"), QStringLiteral("metric"));
    q.addQueryItem(QStringLiteral("appid"), key);
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, key, callback = std::move(callback)]() {
        reply->deleteLater();
        const int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() == QNetworkReply::NoError && httpCode == 200) {
            // Also probe OWM Weather Maps tile access so the user knows if tiles are enabled on this key
            QUrl tileUrl(QStringLiteral("https://tile.openweathermap.org/map/precipitation_new/2/1/1.png"));
            QUrlQuery tq;
            tq.addQueryItem(QStringLiteral("appid"), key);
            tileUrl.setQuery(tq);
            QNetworkRequest treq(tileUrl);
            treq.setHeader(QNetworkRequest::UserAgentHeader,
                           QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
            QNetworkReply *treply = m_nam->get(treq);
            connect(treply, &QNetworkReply::finished, this, [treply, callback]() {
                treply->deleteLater();
                const int tCode = treply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                if (treply->error() == QNetworkReply::NoError && tCode == 200) {
                    callback(true, QStringLiteral("OpenWeatherMap API key verified (forecasts + map tiles active)!"));
                } else {
                    callback(true, QStringLiteral("OpenWeatherMap forecasts verified! (OWM map tiles returned HTTP %1 — free regional radar remains active.)").arg(tCode > 0 ? tCode : 401));
                }
            });
            return;
        }
        if (httpCode == 401) {
            callback(false,
                     QStringLiteral("Invalid or not-yet-active API key (HTTP 401). Note: new OWM keys can take up to 2 hours to activate."));
            return;
        }
        callback(false, QStringLiteral("Verification failed: %1").arg(reply->errorString()));
    });
}

bool OpenWeatherMapProvider::parseCurrentJson(const QByteArray &data,
                                              CurrentWeather &out,
                                              QDateTime *sunriseOut,
                                              QDateTime *sunsetOut,
                                              QString &errorOut)
{
    QJsonParseError jsonErr;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &jsonErr);
    if (jsonErr.error != QJsonParseError::NoError || !doc.isObject()) {
        errorOut = QStringLiteral("Invalid OpenWeatherMap JSON: %1").arg(jsonErr.errorString());
        return false;
    }

    const QJsonObject root = doc.object();
    const QJsonObject mainObj = root.value(QStringLiteral("main")).toObject();
    if (mainObj.isEmpty()) {
        errorOut = root.value(QStringLiteral("message")).toString(
            QStringLiteral("Missing 'main' weather block"));
        return false;
    }

    const QJsonArray weatherArr = root.value(QStringLiteral("weather")).toArray();
    const QJsonObject w0 = weatherArr.isEmpty() ? QJsonObject{} : weatherArr.first().toObject();
    const int owmId = w0.value(QStringLiteral("id")).toInt(800);
    const QString owmIcon = w0.value(QStringLiteral("icon")).toString();

    const QJsonObject windObj = root.value(QStringLiteral("wind")).toObject();
    const QJsonObject cloudsObj = root.value(QStringLiteral("clouds")).toObject();
    const QJsonObject rainObj = root.value(QStringLiteral("rain")).toObject();
    const QJsonObject snowObj = root.value(QStringLiteral("snow")).toObject();
    const QJsonObject sysObj = root.value(QStringLiteral("sys")).toObject();

    out.valid = true;
    out.temperatureC = mainObj.value(QStringLiteral("temp")).toDouble();
    out.feelsLikeC = mainObj.value(QStringLiteral("feels_like")).toDouble(out.temperatureC);
    out.humidity = mainObj.value(QStringLiteral("humidity")).toInt();
    out.dewPointC = WeatherUtils::computeDewPointC(out.temperatureC, out.humidity);
    out.pressureHpa = mainObj.value(QStringLiteral("pressure")).toDouble(1013.25);
    out.windSpeedKmh = windObj.value(QStringLiteral("speed")).toDouble() * 3.6;
    out.windGustsKmh = windObj.value(QStringLiteral("gust")).toDouble(
                           windObj.value(QStringLiteral("speed")).toDouble())
        * 3.6;
    out.windDirectionDeg = windObj.value(QStringLiteral("deg")).toInt();
    out.cloudCover = cloudsObj.value(QStringLiteral("all")).toInt();
    out.precipitationMm = rainObj.value(QStringLiteral("1h")).toDouble(0.0)
        + snowObj.value(QStringLiteral("1h")).toDouble(0.0);
    out.visibilityKm = root.value(QStringLiteral("visibility")).toDouble(10000.0) / 1000.0;
    out.wmoCode = WeatherUtils::owmConditionToWmo(owmId);
    out.isDay = !owmIcon.endsWith(QLatin1Char('n'));
    const QString desc = w0.value(QStringLiteral("description")).toString();
    out.conditionText = desc.isEmpty() ? WeatherUtils::wmoToDescription(out.wmoCode)
                                       : desc.left(1).toUpper() + desc.mid(1);
    out.iconName = WeatherUtils::wmoToIconName(out.wmoCode, out.isDay);
    out.updatedAt = QDateTime::currentDateTime();
    out.providerName = QStringLiteral("OpenWeatherMap");

    const int tzOffsetSecs = root.value(QStringLiteral("timezone")).toInt(0);
    const bool hasTzOffset = root.contains(QStringLiteral("timezone"));
    auto toCityDt = [tzOffsetSecs, hasTzOffset](qint64 epochSecs) -> QDateTime {
        if (hasTzOffset) {
            return QDateTime::fromSecsSinceEpoch(epochSecs, QTimeZone::fromSecondsAheadOfUtc(tzOffsetSecs));
        }
        return QDateTime::fromSecsSinceEpoch(epochSecs);
    };

    if (sunriseOut && sysObj.contains(QStringLiteral("sunrise"))) {
        *sunriseOut = toCityDt(sysObj.value(QStringLiteral("sunrise")).toInteger());
    }
    if (sunsetOut && sysObj.contains(QStringLiteral("sunset"))) {
        *sunsetOut = toCityDt(sysObj.value(QStringLiteral("sunset")).toInteger());
    }
    return true;
}

bool OpenWeatherMapProvider::parseForecastJson(const QByteArray &data,
                                               QVector<HourlyForecast> &hourlyOut,
                                               QVector<DailyForecast> &dailyOut,
                                               QString &errorOut)
{
    QJsonParseError jsonErr;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &jsonErr);
    if (jsonErr.error != QJsonParseError::NoError || !doc.isObject()) {
        errorOut = QStringLiteral("Invalid OpenWeatherMap forecast JSON: %1")
                       .arg(jsonErr.errorString());
        return false;
    }

    const QJsonArray list = doc.object().value(QStringLiteral("list")).toArray();
    if (list.isEmpty()) {
        errorOut = QStringLiteral("Empty OpenWeatherMap forecast list");
        return false;
    }

    hourlyOut.clear();
    dailyOut.clear();

    struct DayAgg {
        double minC = 1e9;
        double maxC = -1e9;
        int maxPop = 0;
        double sumPrecip = 0.0;
        double maxWind = 0.0;
        int reprWmo = 0;
        int bestHourDist = 999;
    };
    QMap<QDate, DayAgg> dayMap;

    const QJsonObject cityObj = doc.object().value(QStringLiteral("city")).toObject();
    const bool hasCityTz = cityObj.contains(QStringLiteral("timezone"));
    const int cityTzOffsetSecs = cityObj.value(QStringLiteral("timezone")).toInt(0);

    for (const QJsonValue &val : list) {
        const QJsonObject item = val.toObject();
        const qint64 epochSecs = item.value(QStringLiteral("dt")).toInteger();
        const QDateTime dt = hasCityTz
            ? QDateTime::fromSecsSinceEpoch(epochSecs, QTimeZone::fromSecondsAheadOfUtc(cityTzOffsetSecs))
            : QDateTime::fromSecsSinceEpoch(epochSecs);
        const QJsonObject mainObj = item.value(QStringLiteral("main")).toObject();
        const QJsonObject windObj = item.value(QStringLiteral("wind")).toObject();
        const QJsonObject cloudsObj = item.value(QStringLiteral("clouds")).toObject();
        const QJsonObject rainObj = item.value(QStringLiteral("rain")).toObject();
        const QJsonObject snowObj = item.value(QStringLiteral("snow")).toObject();
        const QJsonArray wArr = item.value(QStringLiteral("weather")).toArray();
        const QJsonObject w0 = wArr.isEmpty() ? QJsonObject{} : wArr.first().toObject();

        const int wmo = WeatherUtils::owmConditionToWmo(w0.value(QStringLiteral("id")).toInt(800));
        const bool isDay = !w0.value(QStringLiteral("icon")).toString().endsWith(QLatin1Char('n'));
        const double tempC = mainObj.value(QStringLiteral("temp")).toDouble();
        const double windKmh = windObj.value(QStringLiteral("speed")).toDouble() * 3.6;
        const int pop = qRound(item.value(QStringLiteral("pop")).toDouble() * 100.0);
        const double precipMm = rainObj.value(QStringLiteral("3h")).toDouble()
            + snowObj.value(QStringLiteral("3h")).toDouble();

        if (hourlyOut.size() < 40) {
            HourlyForecast hf;
            hf.timestamp = dt;
            hf.temperatureC = tempC;
            hf.feelsLikeC = mainObj.value(QStringLiteral("feels_like")).toDouble(tempC);
            hf.precipitationProb = pop;
            hf.precipitationMm = precipMm;
            hf.windSpeedKmh = windKmh;
            hf.windGustsKmh = windObj.value(QStringLiteral("gust")).toDouble(
                                  windObj.value(QStringLiteral("speed")).toDouble())
                * 3.6;
            hf.windDirectionDeg = windObj.value(QStringLiteral("deg")).toInt();
            hf.pressureHpa = mainObj.value(QStringLiteral("pressure")).toDouble(1013.25);
            hf.cloudCover = cloudsObj.value(QStringLiteral("all")).toInt();
            hf.wmoCode = wmo;
            hf.isDay = isDay;
            hf.iconName = WeatherUtils::wmoToIconName(wmo, isDay);
            hourlyOut.append(hf);
        }

        DayAgg &agg = dayMap[dt.date()];
        agg.minC = std::min(agg.minC, mainObj.value(QStringLiteral("temp_min")).toDouble(tempC));
        agg.maxC = std::max(agg.maxC, mainObj.value(QStringLiteral("temp_max")).toDouble(tempC));
        agg.maxPop = std::max(agg.maxPop, pop);
        agg.sumPrecip += precipMm;
        agg.maxWind = std::max(agg.maxWind, windKmh);
        const int distNoon = std::abs(dt.time().hour() - 12);
        if (distNoon < agg.bestHourDist) {
            agg.bestHourDist = distNoon;
            agg.reprWmo = wmo;
        }
    }

    for (auto it = dayMap.constBegin(); it != dayMap.constEnd(); ++it) {
        DailyForecast df;
        df.date = it.key();
        df.tempMinC = it.value().minC;
        df.tempMaxC = it.value().maxC;
        df.precipitationProbMax = it.value().maxPop;
        df.precipitationSumMm = it.value().sumPrecip;
        df.windSpeedMaxKmh = it.value().maxWind;
        df.wmoCode = it.value().reprWmo;
        df.iconName = WeatherUtils::wmoToIconName(df.wmoCode, true);
        df.conditionText = WeatherUtils::wmoToDescription(df.wmoCode);
        dailyOut.append(df);
    }

    return true;
}

} // namespace PlasmaCast
