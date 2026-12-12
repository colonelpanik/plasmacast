#include "WeatherFormatter.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimeZone>
#include <algorithm>
#include <cmath>

namespace PlasmaCast {

QString WeatherFormatter::formatTemp(double tempC, bool imperial, bool withUnit)
{
    const int val = qRound(imperial ? WeatherUtils::celsiusToFahrenheit(tempC) : tempC);
    if (!withUnit) {
        return QStringLiteral("%1°").arg(val);
    }
    return QStringLiteral("%1°%2").arg(val).arg(imperial ? QStringLiteral("F") : QStringLiteral("C"));
}

QString WeatherFormatter::formatWind(double speedKmh, bool imperial)
{
    if (imperial) {
        return QStringLiteral("%1 mph").arg(qRound(WeatherUtils::kmhToMph(speedKmh)));
    }
    return QStringLiteral("%1 km/h").arg(qRound(speedKmh));
}

QString WeatherFormatter::formatPressure(double hpa, bool imperial)
{
    if (imperial) {
        return QStringLiteral("%1 inHg").arg(WeatherUtils::hpaToInHg(hpa), 0, 'f', 2);
    }
    return QStringLiteral("%1 hPa").arg(qRound(hpa));
}

QString WeatherFormatter::formatPrecip(double mm, bool imperial)
{
    if (imperial) {
        return QStringLiteral("%1 in").arg(WeatherUtils::mmToInches(mm), 0, 'f', 2);
    }
    return QStringLiteral("%1 mm").arg(mm, 0, 'f', 1);
}

QString WeatherFormatter::formatVisibility(double km, bool imperial)
{
    if (imperial) {
        return QStringLiteral("%1 mi").arg(WeatherUtils::kmToMiles(km), 0, 'f', 1);
    }
    return QStringLiteral("%1 km").arg(km, 0, 'f', 1);
}

QString WeatherFormatter::pressureTrendLabel(const CurrentWeather &current,
                                             const QVector<HourlyForecast> &hourly,
                                             bool imperial)
{
    if (!current.valid || hourly.size() < 2) {
        return QStringLiteral("Cloud cover %1%").arg(current.cloudCover);
    }
    const qint64 stepSecs = hourly.at(0).timestamp.secsTo(hourly.at(1).timestamp);
    double deltaHpa = 0.0;
    if (stepSecs >= 7200) {
        deltaHpa = hourly.at(1).pressureHpa - current.pressureHpa;
    } else if (hourly.size() >= 4) {
        deltaHpa = hourly.at(3).pressureHpa - hourly.at(0).pressureHpa;
    } else {
        deltaHpa = hourly.last().pressureHpa - hourly.first().pressureHpa;
    }
    QString arrow = QStringLiteral("→ Steady");
    if (deltaHpa >= 1.2) {
        arrow = QStringLiteral("↑ Rising");
    } else if (deltaHpa <= -1.2) {
        arrow = QStringLiteral("↓ Falling");
    }
    if (std::abs(deltaHpa) < 0.6) {
        return QStringLiteral("%1 • Clouds %2%").arg(arrow).arg(current.cloudCover);
    }
    const QString sign = deltaHpa > 0.0 ? QStringLiteral("+") : QString();
    if (imperial) {
        return QStringLiteral("%1 (%2%3 inHg/3h)")
            .arg(arrow, sign, QString::number(WeatherUtils::hpaToInHg(deltaHpa), 'f', 2));
    }
    return QStringLiteral("%1 (%2%3 hPa/3h)")
        .arg(arrow, sign, QString::number(deltaHpa, 'f', 1));
}

QString WeatherFormatter::dewPointComfortLabel(double dewPointC,
                                               double tempC,
                                               int humidityPercent,
                                               bool imperial)
{
    return QStringLiteral("Dew pt %1 • %2")
        .arg(formatTemp(dewPointC, imperial),
             WeatherUtils::dewPointComfort(dewPointC, tempC, humidityPercent));
}

QString WeatherFormatter::nextPrecipSummary(const QString &minutely15Summary,
                                            const QVector<HourlyForecast> &hourly,
                                            bool use12h)
{
    if (!minutely15Summary.isEmpty()) {
        return minutely15Summary;
    }
    const QDateTime startTs = !hourly.isEmpty() ? hourly.first().timestamp : QDateTime();
    for (int i = 0; i < hourly.size(); ++i) {
        const HourlyForecast &h = hourly.at(i);
        const int hoursAway = (i == 0)
            ? 0
            : ((startTs.isValid() && h.timestamp.isValid())
                   ? qMax(1, qRound(static_cast<double>(startTs.secsTo(h.timestamp)) / 3600.0))
                   : i);
        if (hoursAway > 6) {
            break;
        }
        if (h.precipitationProb >= 40 || h.precipitationMm >= 0.2) {
            const QString ptype = WeatherUtils::precipType(h.wmoCode, h.temperatureC);
            const QString kind = (ptype == QStringLiteral("snow"))
                ? QStringLiteral("Snow")
                : (ptype == QStringLiteral("sleet") ? QStringLiteral("Sleet")
                                                    : (ptype == QStringLiteral("storm") ? QStringLiteral("Storms")
                                                                                        : QStringLiteral("Rain")));
            if (i == 0) {
                return QStringLiteral("%1 now (%2%)").arg(kind).arg(h.precipitationProb);
            }
            return QStringLiteral("%1 likely in ~%2h (%3, %4%)")
                .arg(kind)
                .arg(hoursAway)
                .arg(WeatherUtils::formatClock(h.timestamp, use12h, false))
                .arg(h.precipitationProb);
        }
    }
    return {};
}

QVariantMap WeatherFormatter::astronomyDetails(const LocationInfo &location,
                                               const CurrentWeather &current,
                                               const QVector<HourlyForecast> &hourly,
                                               const QVector<DailyForecast> &daily,
                                               bool use12h)
{
    QDateTime sunrise, sunset, tomSunrise, tomSunset;
    if (!daily.isEmpty()) {
        sunrise = daily.at(0).sunrise;
        sunset = daily.at(0).sunset;
    }
    if (daily.size() > 1) {
        tomSunrise = daily.at(1).sunrise;
        tomSunset = daily.at(1).sunset;
    }

    int nightCloudSum = 0;
    int nightCount = 0;
    int nightMaxPrecip = 0;
    const QDateTime startTs = !hourly.isEmpty() ? hourly.first().timestamp : QDateTime();
    for (int i = 0; i < hourly.size(); ++i) {
        if (startTs.isValid() && hourly.at(i).timestamp.isValid()) {
            if (startTs.secsTo(hourly.at(i).timestamp) > 24 * 3600) {
                break;
            }
        } else if (i >= 24) {
            break;
        }
        if (!hourly.at(i).isDay) {
            nightCloudSum += hourly.at(i).cloudCover;
            nightMaxPrecip = std::max(nightMaxPrecip, hourly.at(i).precipitationProb);
            ++nightCount;
        }
    }
    const int avgNightCloud = (nightCount > 0) ? qRound(static_cast<double>(nightCloudSum) / nightCount)
                                               : current.cloudCover;

    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    QDateTime localNow;
    if (!location.timezone.isEmpty()) {
        const QTimeZone tz(location.timezone.toUtf8());
        if (tz.isValid()) {
            const QDateTime zoned = nowUtc.toTimeZone(tz);
            localNow = QDateTime(zoned.date(), zoned.time());
        }
    }
    if (!localNow.isValid() && sunrise.isValid() && sunrise.timeSpec() == Qt::OffsetFromUTC) {
        localNow = nowUtc.toTimeZone(sunrise.timeZone());
    }
    if (!localNow.isValid()) {
        localNow = QDateTime::currentDateTime();
    }

    return WeatherUtils::computeAstronomyDetails(
        location.latitude,
        sunrise,
        sunset,
        tomSunrise,
        tomSunset,
        avgNightCloud,
        nightMaxPrecip,
        current.visibilityKm,
        nowUtc,
        use12h,
        localNow);
}

QVariantList WeatherFormatter::hourlyChartSeries(const QVector<HourlyForecast> &hourly,
                                                 const QVector<DailyForecast> &daily,
                                                 bool imperial,
                                                 bool use12h)
{
    QVariantList list;
    if (hourly.isEmpty()) {
        return list;
    }
    const QDateTime startTs = hourly.first().timestamp;
    list.reserve(std::min<int>(static_cast<int>(hourly.size()), 49));

    QHash<QDate, QString> sunrises;
    QHash<QDate, QString> sunsets;
    QString fallbackSunrise;
    QString fallbackSunset;
    for (const DailyForecast &d : daily) {
        if (d.sunrise.isValid()) {
            const QString formatted = WeatherUtils::formatClock(d.sunrise, use12h, true);
            sunrises.insert(d.date, formatted);
            if (fallbackSunrise.isEmpty()) {
                fallbackSunrise = formatted;
            }
        }
        if (d.sunset.isValid()) {
            const QString formatted = WeatherUtils::formatClock(d.sunset, use12h, true);
            sunsets.insert(d.date, formatted);
            if (fallbackSunset.isEmpty()) {
                fallbackSunset = formatted;
            }
        }
    }

    auto resolveSunLabel = [](const QHash<QDate, QString> &map,
                              const QDate &date,
                              const QString &fallback) -> QString {
        if (const QString exact = map.value(date); !exact.isEmpty()) {
            return exact;
        }
        if (const QString prev = map.value(date.addDays(-1)); !prev.isEmpty()) {
            return prev;
        }
        if (const QString next = map.value(date.addDays(1)); !next.isEmpty()) {
            return next;
        }
        return fallback;
    };

    for (int i = 0; i < hourly.size(); ++i) {
        const HourlyForecast &h = hourly.at(i);
        const double hoursFromStart = (i == 0)
            ? 0.0
            : ((startTs.isValid() && h.timestamp.isValid())
                   ? (static_cast<double>(startTs.secsTo(h.timestamp)) / 3600.0)
                   : static_cast<double>(i));
        if (hoursFromStart > 48.01 || list.size() >= 49) {
            break;
        }
        const double temp = imperial ? WeatherUtils::celsiusToFahrenheit(h.temperatureC) : h.temperatureC;
        const double feels = imperial ? WeatherUtils::celsiusToFahrenheit(h.feelsLikeC) : h.feelsLikeC;
        const double wind = imperial ? WeatherUtils::kmhToMph(h.windSpeedKmh) : h.windSpeedKmh;
        const double gust = imperial ? WeatherUtils::kmhToMph(h.windGustsKmh) : h.windGustsKmh;
        const double precip = imperial ? WeatherUtils::mmToInches(h.precipitationMm) : h.precipitationMm;
        const double press = imperial ? WeatherUtils::hpaToInHg(h.pressureHpa) : h.pressureHpa;

        bool isSunrise = false;
        bool isSunset = false;
        if (i > 0) {
            const bool prevDay = hourly.at(i - 1).isDay;
            if (!prevDay && h.isDay) {
                isSunrise = true;
            } else if (prevDay && !h.isDay) {
                isSunset = true;
            }
        }

        const QDate d = h.timestamp.date();
        const QString fullTime = h.timestamp.isValid()
            ? (h.timestamp.toString(QStringLiteral("ddd ")) + WeatherUtils::formatClock(h.timestamp, use12h, true))
            : QString();

        list.append(QVariantMap{
            {QStringLiteral("hoursFromStart"), hoursFromStart},
            {QStringLiteral("timeLabel"), i == 0 ? QStringLiteral("Now")
                                                 : WeatherUtils::formatClock(h.timestamp, use12h, false)},
            {QStringLiteral("fullTimeLabel"), fullTime},
            {QStringLiteral("temp"), std::round(temp * 10.0) / 10.0},
            {QStringLiteral("feelsLike"), std::round(feels * 10.0) / 10.0},
            {QStringLiteral("precipProb"), h.precipitationProb},
            {QStringLiteral("precipAmount"), std::round(precip * 100.0) / 100.0},
            {QStringLiteral("precipType"), WeatherUtils::precipType(h.wmoCode, h.temperatureC)},
            {QStringLiteral("windSpeed"), std::round(wind * 10.0) / 10.0},
            {QStringLiteral("windGust"), std::round(gust * 10.0) / 10.0},
            {QStringLiteral("windDirDeg"), h.windDirectionDeg},
            {QStringLiteral("windCompass"), WeatherUtils::windCompassDirection(h.windDirectionDeg)},
            {QStringLiteral("pressure"), std::round(press * 100.0) / 100.0},
            {QStringLiteral("isDay"), h.isDay},
            {QStringLiteral("isSunrise"), isSunrise},
            {QStringLiteral("isSunset"), isSunset},
            {QStringLiteral("sunriseLabel"), resolveSunLabel(sunrises, d, fallbackSunrise)},
            {QStringLiteral("sunsetLabel"), resolveSunLabel(sunsets, d, fallbackSunset)},
        });
    }
    return list;
}

QHash<QString, CityWeatherSummary> WeatherFormatter::parseBatchedSummariesJson(
    const QByteArray &jsonData, const QVector<LocationInfo> &locations)
{
    QHash<QString, CityWeatherSummary> result;
    if (locations.isEmpty()) {
        return result;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(jsonData);
    QVector<QJsonObject> entries;
    if (doc.isArray()) {
        const QJsonArray arr = doc.array();
        entries.reserve(arr.size());
        for (const QJsonValue &v : arr) {
            entries.append(v.toObject());
        }
    } else if (doc.isObject()) {
        entries.append(doc.object());
    } else {
        return result;
    }

    const int n = std::min<int>(static_cast<int>(entries.size()), static_cast<int>(locations.size()));
    for (int i = 0; i < n; ++i) {
        const QJsonObject entry = entries.at(i);
        const QJsonObject cur = entry.value(QStringLiteral("current")).toObject();
        if (cur.isEmpty()) {
            continue;
        }
        const int wmo = cur.value(QStringLiteral("weather_code")).toInt();
        const bool isDay = cur.value(QStringLiteral("is_day")).toInt(1) != 0;
        CityWeatherSummary sum;
        sum.valid = true;
        sum.temperatureC = cur.value(QStringLiteral("temperature_2m")).toDouble();
        sum.wmoCode = wmo;
        sum.isDay = isDay;
        sum.conditionText = WeatherUtils::wmoToDescription(wmo);
        sum.iconName = WeatherUtils::wmoToIconName(wmo, isDay);
        sum.windSpeedKmh = cur.value(QStringLiteral("wind_speed_10m")).toDouble();
        sum.humidity = cur.value(QStringLiteral("relative_humidity_2m")).toInt();
        sum.timezone = entry.value(QStringLiteral("timezone")).toString(locations.at(i).timezone);
        result.insert(locations.at(i).id, sum);
    }
    return result;
}

QVariantMap WeatherFormatter::parseModelComparisonJson(const QByteArray &jsonData, bool imperial, bool use12h)
{
    const QJsonDocument doc = QJsonDocument::fromJson(jsonData);
    if (!doc.isObject()) {
        return {};
    }
    const QJsonObject hourly = doc.object().value(QStringLiteral("hourly")).toObject();
    const QJsonArray times = hourly.value(QStringLiteral("time")).toArray();
    if (times.isEmpty()) {
        return {};
    }

    const QDateTime nowLocal = QDateTime::currentDateTime();
    int startIdx = 0;
    for (int i = 0; i < times.size(); ++i) {
        const QDateTime dt = QDateTime::fromString(times.at(i).toString(), Qt::ISODate);
        if (dt.isValid() && dt >= nowLocal.addSecs(-3599)) {
            startIdx = i;
            break;
        }
    }
    const int endIdx = std::min<int>(static_cast<int>(times.size()), startIdx + 48);
    const int count = std::max(0, endIdx - startIdx);
    if (count < 2) {
        return {};
    }

    QVariantList labels;
    QVariantList fullLabels;
    labels.reserve(count);
    fullLabels.reserve(count);
    for (int i = startIdx; i < endIdx; ++i) {
        const QDateTime dt = QDateTime::fromString(times.at(i).toString(), Qt::ISODate);
        labels.append(i == startIdx ? QStringLiteral("Now")
                                    : WeatherUtils::formatClock(dt, use12h, false));
        fullLabels.append(dt.isValid()
                              ? (dt.toString(QStringLiteral("ddd ")) + WeatherUtils::formatClock(dt, use12h, true))
                              : times.at(i).toString());
    }

    struct ModelDef {
        const char *key;
        const char *name;
        const char *color;
    };
    static const ModelDef defs[] = {
        {"ecmwf_ifs025", "ECMWF", "#38bdf8"},
        {"gfs_seamless", "GFS", "#f97316"},
        {"icon_seamless", "ICON", "#a855f7"},
        {"meteofrance_seamless", "Météo-France", "#22c55e"},
        {"gem_seamless", "GEM", "#ec4899"},
    };

    QVariantList modelsOut;
    for (const ModelDef &def : defs) {
        const QString tempKey = QStringLiteral("temperature_2m_") + QLatin1String(def.key);
        const QString precKey = QStringLiteral("precipitation_") + QLatin1String(def.key);
        const QJsonArray tArr = hourly.value(tempKey).toArray();
        const QJsonArray pArr = hourly.value(precKey).toArray();
        if (tArr.size() <= startIdx) {
            continue;
        }
        QVariantList temps;
        QVariantList precips;
        temps.reserve(count);
        precips.reserve(count);
        bool hasAnyValid = false;
        for (int i = startIdx; i < endIdx; ++i) {
            const QJsonValue tv = (i < tArr.size()) ? tArr.at(i) : QJsonValue();
            if (!tv.isNull() && !tv.isUndefined()) {
                double t = tv.toDouble();
                if (imperial) {
                    t = WeatherUtils::celsiusToFahrenheit(t);
                }
                temps.append(std::round(t * 10.0) / 10.0);
                hasAnyValid = true;
            } else {
                temps.append(QVariant());
            }
            const QJsonValue pv = (i < pArr.size()) ? pArr.at(i) : QJsonValue();
            if (!pv.isNull() && !pv.isUndefined()) {
                double p = pv.toDouble(0.0);
                if (imperial) {
                    p = WeatherUtils::mmToInches(p);
                }
                precips.append(std::round(p * 100.0) / 100.0);
            } else {
                precips.append(0.0);
            }
        }
        if (hasAnyValid) {
            modelsOut.append(QVariantMap{
                {QStringLiteral("id"), QLatin1String(def.key)},
                {QStringLiteral("name"), QString::fromUtf8(def.name)},
                {QStringLiteral("color"), QLatin1String(def.color)},
                {QStringLiteral("temps"), temps},
                {QStringLiteral("precips"), precips},
            });
        }
    }

    return QVariantMap{
        {QStringLiteral("valid"), !modelsOut.isEmpty()},
        {QStringLiteral("labels"), labels},
        {QStringLiteral("fullLabels"), fullLabels},
        {QStringLiteral("models"), modelsOut},
    };
}

} // namespace PlasmaCast
