#include "WeatherTypes.h"

#include <QJsonArray>
#include <QtMath>
#include <cmath>

namespace PlasmaCast {

QString LocationInfo::displayName() const
{
    QStringList parts;
    if (!name.isEmpty()) {
        parts << name;
    }
    if (!region.isEmpty() && region != name) {
        parts << region;
    }
    if (!countryCode.isEmpty()) {
        parts << countryCode;
    } else if (!country.isEmpty()) {
        parts << country;
    }
    return parts.join(QStringLiteral(", "));
}

QJsonObject LocationInfo::toJson() const
{
    return QJsonObject{
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), name},
        {QStringLiteral("region"), region},
        {QStringLiteral("country"), country},
        {QStringLiteral("countryCode"), countryCode},
        {QStringLiteral("latitude"), latitude},
        {QStringLiteral("longitude"), longitude},
        {QStringLiteral("timezone"), timezone},
    };
}

LocationInfo LocationInfo::fromJson(const QJsonObject &obj)
{
    LocationInfo loc;
    loc.id = obj.value(QStringLiteral("id")).toString();
    loc.name = obj.value(QStringLiteral("name")).toString();
    loc.region = obj.value(QStringLiteral("region")).toString();
    loc.country = obj.value(QStringLiteral("country")).toString();
    loc.countryCode = obj.value(QStringLiteral("countryCode")).toString();
    loc.latitude = obj.value(QStringLiteral("latitude")).toDouble();
    loc.longitude = obj.value(QStringLiteral("longitude")).toDouble();
    loc.timezone = obj.value(QStringLiteral("timezone")).toString(QStringLiteral("auto"));
    if (loc.id.isEmpty() && !loc.name.isEmpty()) {
        loc.id = QStringLiteral("%1_%2_%3")
                     .arg(loc.name)
                     .arg(loc.latitude, 0, 'f', 3)
                     .arg(loc.longitude, 0, 'f', 3);
    }
    return loc;
}

bool LocationInfo::operator==(const LocationInfo &other) const
{
    if (!id.isEmpty() && !other.id.isEmpty()) {
        return id == other.id;
    }
    return name == other.name && std::abs(latitude - other.latitude) < 0.01
        && std::abs(longitude - other.longitude) < 0.01;
}

QString WeatherUtils::wmoToDescription(int wmoCode)
{
    switch (wmoCode) {
    case 0:
        return QStringLiteral("Clear Sky");
    case 1:
        return QStringLiteral("Mainly Clear");
    case 2:
        return QStringLiteral("Partly Cloudy");
    case 3:
        return QStringLiteral("Overcast");
    case 45:
        return QStringLiteral("Fog");
    case 48:
        return QStringLiteral("Rime Fog");
    case 51:
        return QStringLiteral("Light Drizzle");
    case 53:
        return QStringLiteral("Moderate Drizzle");
    case 55:
        return QStringLiteral("Dense Drizzle");
    case 56:
    case 57:
        return QStringLiteral("Freezing Drizzle");
    case 61:
        return QStringLiteral("Light Rain");
    case 63:
        return QStringLiteral("Moderate Rain");
    case 65:
        return QStringLiteral("Heavy Rain");
    case 66:
    case 67:
        return QStringLiteral("Freezing Rain");
    case 71:
        return QStringLiteral("Light Snow");
    case 73:
        return QStringLiteral("Moderate Snow");
    case 75:
        return QStringLiteral("Heavy Snow");
    case 77:
        return QStringLiteral("Snow Grains");
    case 80:
        return QStringLiteral("Light Showers");
    case 81:
        return QStringLiteral("Moderate Showers");
    case 82:
        return QStringLiteral("Violent Showers");
    case 85:
    case 86:
        return QStringLiteral("Snow Showers");
    case 95:
        return QStringLiteral("Thunderstorm");
    case 96:
    case 99:
        return QStringLiteral("Thunderstorm with Hail");
    default:
        return QStringLiteral("Unknown");
    }
}

QString WeatherUtils::wmoToIconName(int wmoCode, bool isDay)
{
    switch (wmoCode) {
    case 0:
        return isDay ? QStringLiteral("weather-clear") : QStringLiteral("weather-clear-night");
    case 1:
    case 2:
        return isDay ? QStringLiteral("weather-few-clouds")
                     : QStringLiteral("weather-few-clouds-night");
    case 3:
        return QStringLiteral("weather-many-clouds");
    case 45:
    case 48:
        return QStringLiteral("weather-mist");
    case 51:
    case 53:
    case 55:
        return QStringLiteral("weather-showers-scattered");
    case 56:
    case 57:
    case 66:
    case 67:
        return QStringLiteral("weather-freezing-rain");
    case 61:
    case 80:
        return isDay ? QStringLiteral("weather-showers-scattered-day")
                     : QStringLiteral("weather-showers-scattered-night");
    case 63:
    case 65:
    case 81:
    case 82:
        return QStringLiteral("weather-showers");
    case 71:
    case 73:
    case 77:
    case 85:
        return QStringLiteral("weather-snow-scattered");
    case 75:
    case 86:
        return QStringLiteral("weather-snow");
    case 95:
        return QStringLiteral("weather-storm");
    case 96:
    case 99:
        return QStringLiteral("weather-hail");
    default:
        return QStringLiteral("weather-none-available");
    }
}

int WeatherUtils::owmConditionToWmo(int owmId)
{
    if (owmId >= 200 && owmId < 300) {
        return (owmId >= 212) ? 99 : 95;
    }
    if (owmId >= 300 && owmId < 400) {
        return (owmId <= 301) ? 51 : 53;
    }
    if (owmId == 511) {
        return 66;
    }
    if (owmId >= 500 && owmId < 510) {
        if (owmId == 500)
            return 61;
        if (owmId == 501)
            return 63;
        return 65;
    }
    if (owmId >= 520 && owmId < 600) {
        return (owmId == 520) ? 80 : 81;
    }
    if (owmId >= 600 && owmId < 700) {
        if (owmId == 600)
            return 71;
        if (owmId == 601)
            return 73;
        if (owmId == 602)
            return 75;
        return 85;
    }
    if (owmId >= 700 && owmId < 800) {
        return 45;
    }
    if (owmId == 800) {
        return 0;
    }
    if (owmId == 801) {
        return 1;
    }
    if (owmId == 802) {
        return 2;
    }
    if (owmId == 803 || owmId == 804) {
        return 3;
    }
    return 0;
}

QString WeatherUtils::windCompassDirection(int degrees)
{
    static const QStringList dirs = {
        QStringLiteral("N"),  QStringLiteral("NNE"), QStringLiteral("NE"), QStringLiteral("ENE"),
        QStringLiteral("E"),  QStringLiteral("ESE"), QStringLiteral("SE"), QStringLiteral("SSE"),
        QStringLiteral("S"),  QStringLiteral("SSW"), QStringLiteral("SW"), QStringLiteral("WSW"),
        QStringLiteral("W"),  QStringLiteral("WNW"), QStringLiteral("NW"), QStringLiteral("NNW"),
    };
    const int normalized = ((degrees % 360) + 360) % 360;
    const int idx = qRound(normalized / 22.5) % 16;
    return dirs.at(idx);
}

double WeatherUtils::celsiusToFahrenheit(double c)
{
    return (c * 9.0 / 5.0) + 32.0;
}

double WeatherUtils::kmhToMph(double kmh)
{
    return kmh * 0.6213711922;
}

double WeatherUtils::hpaToInHg(double hpa)
{
    return hpa * 0.0295299831;
}

double WeatherUtils::mmToInches(double mm)
{
    return mm * 0.0393700787;
}

double WeatherUtils::kmToMiles(double km)
{
    return km * 0.6213711922;
}

double WeatherUtils::computeDewPointC(double tempC, int humidityPercent)
{
    const double rh = qBound(1.0, static_cast<double>(humidityPercent), 100.0);
    constexpr double a = 17.625;
    constexpr double b = 243.04;
    const double alpha = std::log(rh / 100.0) + (a * tempC) / (b + tempC);
    return (b * alpha) / (a - alpha);
}

double WeatherUtils::moonCycleFraction(const QDateTime &utc)
{
    // Synodic month reference: known New Moon 2000-01-06 18:14 UTC (JD 2451550.26)
    constexpr double synodicDays = 29.53058867;
    const qint64 refSecs = 947182440; // 2000-01-06T18:14:00Z
    const double daysSince = static_cast<double>(utc.toSecsSinceEpoch() - refSecs) / 86400.0;
    double frac = std::fmod(daysSince / synodicDays, 1.0);
    if (frac < 0.0) {
        frac += 1.0;
    }
    return frac;
}

QString WeatherUtils::moonPhaseName(const QDateTime &utc)
{
    const double f = moonCycleFraction(utc);
    const int idx = qRound(f * 8.0) % 8;
    static const QStringList names = {
        QStringLiteral("New Moon"),
        QStringLiteral("Waxing Crescent"),
        QStringLiteral("First Quarter"),
        QStringLiteral("Waxing Gibbous"),
        QStringLiteral("Full Moon"),
        QStringLiteral("Waning Gibbous"),
        QStringLiteral("Last Quarter"),
        QStringLiteral("Waning Crescent"),
    };
    return names.at(idx);
}

QString WeatherUtils::moonPhaseGlyph(const QDateTime &utc)
{
    const double f = moonCycleFraction(utc);
    const int idx = qRound(f * 8.0) % 8;
    static const QStringList glyphs = {
        QStringLiteral("🌑"),
        QStringLiteral("🌒"),
        QStringLiteral("🌓"),
        QStringLiteral("🌔"),
        QStringLiteral("🌕"),
        QStringLiteral("🌖"),
        QStringLiteral("🌗"),
        QStringLiteral("🌘"),
    };
    return glyphs.at(idx);
}

int WeatherUtils::moonIlluminationPercent(const QDateTime &utc)
{
    const double f = moonCycleFraction(utc);
    const double illum = 0.5 * (1.0 - std::cos(2.0 * M_PI * f));
    return qBound(0, qRound(illum * 100.0), 100);
}

QString WeatherUtils::aqiCategory(int usAqi)
{
    if (usAqi < 0) {
        return QStringLiteral("Unavailable");
    }
    if (usAqi <= 50) {
        return QStringLiteral("Good");
    }
    if (usAqi <= 100) {
        return QStringLiteral("Moderate");
    }
    if (usAqi <= 150) {
        return QStringLiteral("Unhealthy (Sensitive)");
    }
    if (usAqi <= 200) {
        return QStringLiteral("Unhealthy");
    }
    if (usAqi <= 300) {
        return QStringLiteral("Very Unhealthy");
    }
    return QStringLiteral("Hazardous");
}

QString WeatherUtils::dewPointComfort(double dewPointC)
{
    if (dewPointC < 10.0) {
        return QStringLiteral("Dry");
    }
    if (dewPointC < 16.0) {
        return QStringLiteral("Comfortable");
    }
    if (dewPointC < 20.0) {
        return QStringLiteral("Humid");
    }
    if (dewPointC < 24.0) {
        return QStringLiteral("Muggy");
    }
    return QStringLiteral("Oppressive");
}

QString WeatherUtils::dewPointComfort(double dewPointC, double tempC, int humidityPercent)
{
    if (dewPointC < 10.0) {
        if (tempC <= 0.0) {
            return humidityPercent >= 80 ? QStringLiteral("Freezing") : QStringLiteral("Crisp");
        }
        if (tempC < 12.0) {
            if (humidityPercent >= 85) {
                return QStringLiteral("Damp");
            }
            if (humidityPercent >= 50) {
                return QStringLiteral("Crisp");
            }
            return QStringLiteral("Dry");
        }
    }
    return dewPointComfort(dewPointC);
}

QString WeatherUtils::precipType(int wmoCode, double tempC)
{
    if (wmoCode == 95 || wmoCode == 96 || wmoCode == 99) {
        return QStringLiteral("storm");
    }
    if (wmoCode == 56 || wmoCode == 57 || wmoCode == 66 || wmoCode == 67) {
        return QStringLiteral("sleet");
    }
    if ((wmoCode >= 71 && wmoCode <= 77) || wmoCode == 85 || wmoCode == 86) {
        return QStringLiteral("snow");
    }
    if (tempC <= 0.5 && (wmoCode >= 51 && wmoCode <= 82)) {
        return QStringLiteral("snow");
    }
    return QStringLiteral("rain");
}

QString WeatherUtils::formatClock(const QDateTime &dt, bool use12h, bool includeMinutes)
{
    if (!dt.isValid()) {
        return includeMinutes ? QStringLiteral("--:--") : QStringLiteral("--");
    }
    if (use12h) {
        return includeMinutes
            ? dt.toString(QStringLiteral("h:mm AP"))
            : dt.toString(QStringLiteral("h AP"));
    }
    return includeMinutes
        ? dt.toString(QStringLiteral("HH:mm"))
        : dt.toString(QStringLiteral("HH:00"));
}

QVariantMap WeatherUtils::computeAstronomyDetails(double latitude,
                                                  const QDateTime &sunrise,
                                                  const QDateTime &sunset,
                                                  const QDateTime &tomorrowSunrise,
                                                  const QDateTime &tomorrowSunset,
                                                  int nightCloudCover,
                                                  int nightMaxPrecipProb,
                                                  double visibilityKm,
                                                  const QDateTime &nowUtc,
                                                  bool use12h,
                                                  const QDateTime &localNow)
{
    QVariantMap out;
    const double moonPhaseFrac = moonCycleFraction(nowUtc);
    const int moonIllum = moonIlluminationPercent(nowUtc);
    const QString moonName = moonPhaseName(nowUtc);
    const QString moonGlyph = moonPhaseGlyph(nowUtc);

    // Stargazing score (0..100 -> 1..5 stars)
    double score = 100.0;
    score -= 0.85 * qBound(0, nightCloudCover, 100);
    score -= 0.22 * qBound(0, moonIllum, 100);
    if (visibilityKm < 10.0) {
        score -= (10.0 - qMax(0.0, visibilityKm)) * 2.5;
    }
    if (nightMaxPrecipProb >= 40) {
        score -= 25.0;
    }
    const int clampedScore = qBound(0, qRound(score), 100);
    int stars = 1;
    QString rating = QStringLiteral("Overcast");
    if (clampedScore >= 80) {
        stars = 5;
        rating = QStringLiteral("Excellent");
    } else if (clampedScore >= 62) {
        stars = 4;
        rating = QStringLiteral("Good");
    } else if (clampedScore >= 42) {
        stars = 3;
        rating = QStringLiteral("Fair");
    } else if (clampedScore >= 22) {
        stars = 2;
        rating = QStringLiteral("Poor");
    }
    const QString starGlyphs = QString(stars, QChar(0x2605)) + QString(5 - stars, QChar(0x2606));

    out.insert(QStringLiteral("valid"), sunrise.isValid() && sunset.isValid());
    out.insert(QStringLiteral("moonName"), moonName);
    out.insert(QStringLiteral("moonGlyph"), moonGlyph);
    out.insert(QStringLiteral("moonIllumination"), moonIllum);
    out.insert(QStringLiteral("moonPhaseFraction"), moonPhaseFrac);
    out.insert(QStringLiteral("daylightProgress"), -1.0);
    out.insert(QStringLiteral("goldenHourFraction"), 0.14);
    out.insert(QStringLiteral("stargazingScore"), clampedScore);
    out.insert(QStringLiteral("stargazingStars"), stars);
    out.insert(QStringLiteral("stargazingStarGlyphs"), starGlyphs);
    out.insert(QStringLiteral("stargazingRating"), rating);
    out.insert(QStringLiteral("stargazingSummary"), QStringLiteral("%1 %2").arg(starGlyphs, rating));
    out.insert(QStringLiteral("nightCloudCover"), qBound(0, nightCloudCover, 100));

    if (!sunrise.isValid() || !sunset.isValid()) {
        out.insert(QStringLiteral("daylightDuration"), QStringLiteral("--"));
        out.insert(QStringLiteral("daylightDelta"), QString());
        out.insert(QStringLiteral("civilDawn"), QStringLiteral("--:--"));
        out.insert(QStringLiteral("civilDusk"), QStringLiteral("--:--"));
        out.insert(QStringLiteral("goldenHourAm"), QStringLiteral("--"));
        out.insert(QStringLiteral("goldenHourPm"), QStringLiteral("--"));
        return out;
    }

    const qint64 daySecs = qMax<qint64>(0, sunrise.secsTo(sunset));
    const int dayHours = static_cast<int>(daySecs / 3600);
    const int dayMins = static_cast<int>((daySecs % 3600) / 60);
    out.insert(QStringLiteral("daylightDuration"), QStringLiteral("%1h %2m").arg(dayHours).arg(dayMins));

    QString deltaStr;
    if (tomorrowSunrise.isValid() && tomorrowSunset.isValid()) {
        const qint64 tomSecs = qMax<qint64>(0, tomorrowSunrise.secsTo(tomorrowSunset));
        const int diffMins = qRound(static_cast<double>(tomSecs - daySecs) / 60.0);
        if (diffMins > 0) {
            deltaStr = QStringLiteral("+%1m tomorrow").arg(diffMins);
        } else if (diffMins < 0) {
            deltaStr = QStringLiteral("%1m tomorrow").arg(diffMins);
        } else {
            deltaStr = QStringLiteral("Same tomorrow");
        }
    }
    out.insert(QStringLiteral("daylightDelta"), deltaStr);

    // Solar noon midpoint & NOAA solar declination hour-angle calculation
    const QDateTime solarNoon = sunrise.addSecs(daySecs / 2);
    const int dayOfYear = sunrise.date().dayOfYear();
    const double declRad = qDegreesToRadians(23.44 * std::sin(2.0 * M_PI * (dayOfYear - 81) / 365.0));
    const double latRad = qDegreesToRadians(qBound(-89.0, latitude, 89.0));
    const double denom = std::cos(latRad) * std::cos(declRad);

    auto halfDaySecsForElevation = [&](double elevDeg, qint64 fallbackSecs) -> qint64 {
        if (std::abs(denom) < 1e-6) {
            return fallbackSecs;
        }
        const double cosH = (std::sin(qDegreesToRadians(elevDeg)) - std::sin(latRad) * std::sin(declRad)) / denom;
        if (cosH >= 1.0) {
            return 0; // Sun never reaches this elevation (e.g. +6° in high-latitude winter)
        }
        if (cosH <= -1.0) {
            return 12LL * 3600; // Sun stays above this elevation all night (polar summer)
        }
        const double hourAngleDeg = qRadiansToDegrees(std::acos(cosH));
        return qRound64((hourAngleDeg / 15.0) * 3600.0);
    };

    const qint64 halfDayActual = daySecs / 2;
    const qint64 civilHalf = qMax(halfDayActual + 1200, halfDaySecsForElevation(-6.0, halfDayActual + 2100));
    const qint64 goldenHalf = halfDaySecsForElevation(6.0, qMax<qint64>(0, halfDayActual - 2400));

    const QDateTime civilDawn = solarNoon.addSecs(-civilHalf);
    const QDateTime civilDusk = solarNoon.addSecs(civilHalf);
    out.insert(QStringLiteral("civilDawn"), formatClock(civilDawn, use12h, true));
    out.insert(QStringLiteral("civilDusk"), formatClock(civilDusk, use12h, true));

    if (daySecs > 0) {
        const QDateTime refLocal = localNow.isValid() ? localNow : QDateTime::currentDateTime();
        const qint64 elapsed = sunrise.secsTo(refLocal);
        if (elapsed >= 0 && elapsed <= daySecs) {
            out.insert(QStringLiteral("daylightProgress"),
                       static_cast<double>(elapsed) / static_cast<double>(daySecs));
        } else {
            out.insert(QStringLiteral("daylightProgress"), -1.0);
        }
        const double ghSecs = (goldenHalf <= 0 || goldenHalf >= halfDayActual)
            ? static_cast<double>(halfDayActual) * 0.45
            : static_cast<double>(halfDayActual - goldenHalf);
        out.insert(QStringLiteral("goldenHourFraction"),
                   qBound(0.05, ghSecs / static_cast<double>(daySecs), 0.45));
    }

    if (goldenHalf <= 0 || goldenHalf >= halfDayActual) {
        // High-latitude winter: sun stays below +6° all day -> continuous low-sun golden light
        const QString allDay = QStringLiteral("%1 – %2")
            .arg(formatClock(sunrise, use12h, true), formatClock(sunset, use12h, true));
        out.insert(QStringLiteral("goldenHourAm"), allDay);
        out.insert(QStringLiteral("goldenHourPm"), QStringLiteral("All daylight (low sun)"));
    } else {
        const QDateTime amEnd = solarNoon.addSecs(-goldenHalf);
        const QDateTime pmStart = solarNoon.addSecs(goldenHalf);
        out.insert(QStringLiteral("goldenHourAm"),
                   QStringLiteral("%1 – %2").arg(formatClock(sunrise, use12h, true),
                                                 formatClock(amEnd, use12h, true)));
        out.insert(QStringLiteral("goldenHourPm"),
                   QStringLiteral("%1 – %2").arg(formatClock(pmStart, use12h, true),
                                                 formatClock(sunset, use12h, true)));
    }

    return out;
}

QJsonObject CurrentWeather::toJson() const
{
    return QJsonObject{
        {QStringLiteral("valid"), valid},
        {QStringLiteral("temperatureC"), temperatureC},
        {QStringLiteral("feelsLikeC"), feelsLikeC},
        {QStringLiteral("humidity"), humidity},
        {QStringLiteral("dewPointC"), dewPointC},
        {QStringLiteral("pressureHpa"), pressureHpa},
        {QStringLiteral("windSpeedKmh"), windSpeedKmh},
        {QStringLiteral("windGustsKmh"), windGustsKmh},
        {QStringLiteral("windDirectionDeg"), windDirectionDeg},
        {QStringLiteral("uvIndex"), uvIndex},
        {QStringLiteral("cloudCover"), cloudCover},
        {QStringLiteral("precipitationMm"), precipitationMm},
        {QStringLiteral("visibilityKm"), visibilityKm},
        {QStringLiteral("wmoCode"), wmoCode},
        {QStringLiteral("conditionText"), conditionText},
        {QStringLiteral("iconName"), iconName},
        {QStringLiteral("isDay"), isDay},
        {QStringLiteral("updatedAt"), updatedAt.isValid() ? updatedAt.toUTC().toString(Qt::ISODate) : QString()},
        {QStringLiteral("providerName"), providerName},
    };
}

CurrentWeather CurrentWeather::fromJson(const QJsonObject &obj)
{
    CurrentWeather cw;
    cw.valid = obj.value(QStringLiteral("valid")).toBool(false);
    cw.temperatureC = obj.value(QStringLiteral("temperatureC")).toDouble();
    cw.feelsLikeC = obj.value(QStringLiteral("feelsLikeC")).toDouble();
    cw.humidity = obj.value(QStringLiteral("humidity")).toInt();
    cw.dewPointC = obj.value(QStringLiteral("dewPointC")).toDouble();
    cw.pressureHpa = obj.value(QStringLiteral("pressureHpa")).toDouble(1013.25);
    cw.windSpeedKmh = obj.value(QStringLiteral("windSpeedKmh")).toDouble();
    cw.windGustsKmh = obj.value(QStringLiteral("windGustsKmh")).toDouble();
    cw.windDirectionDeg = obj.value(QStringLiteral("windDirectionDeg")).toInt();
    cw.uvIndex = obj.value(QStringLiteral("uvIndex")).toDouble();
    cw.cloudCover = obj.value(QStringLiteral("cloudCover")).toInt();
    cw.precipitationMm = obj.value(QStringLiteral("precipitationMm")).toDouble();
    cw.visibilityKm = obj.value(QStringLiteral("visibilityKm")).toDouble(10.0);
    cw.wmoCode = obj.value(QStringLiteral("wmoCode")).toInt();
    cw.conditionText = obj.value(QStringLiteral("conditionText")).toString();
    cw.iconName = obj.value(QStringLiteral("iconName")).toString(QStringLiteral("weather-clear"));
    cw.isDay = obj.value(QStringLiteral("isDay")).toBool(true);
    const QString ts = obj.value(QStringLiteral("updatedAt")).toString();
    if (!ts.isEmpty()) {
        cw.updatedAt = QDateTime::fromString(ts, Qt::ISODate).toLocalTime();
    }
    cw.providerName = obj.value(QStringLiteral("providerName")).toString();
    return cw;
}

QJsonObject WeatherBundle::toJson() const
{
    QJsonArray hourlyArr;
    for (const HourlyForecast &h : hourly) {
        hourlyArr.append(QJsonObject{
            {QStringLiteral("timestamp"), h.timestamp.toString(Qt::ISODate)},
            {QStringLiteral("temperatureC"), h.temperatureC},
            {QStringLiteral("feelsLikeC"), h.feelsLikeC},
            {QStringLiteral("precipitationProb"), h.precipitationProb},
            {QStringLiteral("precipitationMm"), h.precipitationMm},
            {QStringLiteral("windSpeedKmh"), h.windSpeedKmh},
            {QStringLiteral("windGustsKmh"), h.windGustsKmh},
            {QStringLiteral("windDirectionDeg"), h.windDirectionDeg},
            {QStringLiteral("pressureHpa"), h.pressureHpa},
            {QStringLiteral("cloudCover"), h.cloudCover},
            {QStringLiteral("wmoCode"), h.wmoCode},
            {QStringLiteral("iconName"), h.iconName},
            {QStringLiteral("isDay"), h.isDay},
        });
    }

    QJsonArray dailyArr;
    for (const DailyForecast &d : daily) {
        dailyArr.append(QJsonObject{
            {QStringLiteral("date"), d.date.toString(Qt::ISODate)},
            {QStringLiteral("tempMaxC"), d.tempMaxC},
            {QStringLiteral("tempMinC"), d.tempMinC},
            {QStringLiteral("precipitationProbMax"), d.precipitationProbMax},
            {QStringLiteral("precipitationSumMm"), d.precipitationSumMm},
            {QStringLiteral("windSpeedMaxKmh"), d.windSpeedMaxKmh},
            {QStringLiteral("uvIndexMax"), d.uvIndexMax},
            {QStringLiteral("sunrise"), d.sunrise.isValid() ? d.sunrise.toString(Qt::ISODate) : QString()},
            {QStringLiteral("sunset"), d.sunset.isValid() ? d.sunset.toString(Qt::ISODate) : QString()},
            {QStringLiteral("wmoCode"), d.wmoCode},
            {QStringLiteral("iconName"), d.iconName},
            {QStringLiteral("conditionText"), d.conditionText},
        });
    }

    return QJsonObject{
        {QStringLiteral("current"), current.toJson()},
        {QStringLiteral("hourly"), hourlyArr},
        {QStringLiteral("daily"), dailyArr},
        {QStringLiteral("timezone"), timezone},
    };
}

WeatherBundle WeatherBundle::fromJson(const QJsonObject &obj)
{
    WeatherBundle b;
    b.current = CurrentWeather::fromJson(obj.value(QStringLiteral("current")).toObject());
    b.timezone = obj.value(QStringLiteral("timezone")).toString();

    const QJsonArray hourlyArr = obj.value(QStringLiteral("hourly")).toArray();
    b.hourly.reserve(hourlyArr.size());
    for (const QJsonValue &val : hourlyArr) {
        const QJsonObject ho = val.toObject();
        HourlyForecast h;
        h.timestamp = QDateTime::fromString(ho.value(QStringLiteral("timestamp")).toString(), Qt::ISODate);
        h.temperatureC = ho.value(QStringLiteral("temperatureC")).toDouble();
        h.feelsLikeC = ho.value(QStringLiteral("feelsLikeC")).toDouble(h.temperatureC);
        h.precipitationProb = ho.value(QStringLiteral("precipitationProb")).toInt();
        h.precipitationMm = ho.value(QStringLiteral("precipitationMm")).toDouble();
        h.windSpeedKmh = ho.value(QStringLiteral("windSpeedKmh")).toDouble();
        h.windGustsKmh = ho.value(QStringLiteral("windGustsKmh")).toDouble(h.windSpeedKmh);
        h.windDirectionDeg = ho.value(QStringLiteral("windDirectionDeg")).toInt();
        h.pressureHpa = ho.value(QStringLiteral("pressureHpa")).toDouble(1013.25);
        h.cloudCover = ho.value(QStringLiteral("cloudCover")).toInt();
        h.wmoCode = ho.value(QStringLiteral("wmoCode")).toInt();
        h.iconName = ho.value(QStringLiteral("iconName")).toString(QStringLiteral("weather-clear"));
        h.isDay = ho.value(QStringLiteral("isDay")).toBool(true);
        b.hourly.append(h);
    }

    const QJsonArray dailyArr = obj.value(QStringLiteral("daily")).toArray();
    b.daily.reserve(dailyArr.size());
    for (const QJsonValue &val : dailyArr) {
        const QJsonObject dobj = val.toObject();
        DailyForecast d;
        d.date = QDate::fromString(dobj.value(QStringLiteral("date")).toString(), Qt::ISODate);
        d.tempMaxC = dobj.value(QStringLiteral("tempMaxC")).toDouble();
        d.tempMinC = dobj.value(QStringLiteral("tempMinC")).toDouble();
        d.precipitationProbMax = dobj.value(QStringLiteral("precipitationProbMax")).toInt();
        d.precipitationSumMm = dobj.value(QStringLiteral("precipitationSumMm")).toDouble();
        d.windSpeedMaxKmh = dobj.value(QStringLiteral("windSpeedMaxKmh")).toDouble();
        d.uvIndexMax = dobj.value(QStringLiteral("uvIndexMax")).toDouble();
        const QString sr = dobj.value(QStringLiteral("sunrise")).toString();
        const QString ss = dobj.value(QStringLiteral("sunset")).toString();
        if (!sr.isEmpty()) {
            d.sunrise = QDateTime::fromString(sr, Qt::ISODate);
        }
        if (!ss.isEmpty()) {
            d.sunset = QDateTime::fromString(ss, Qt::ISODate);
        }
        d.wmoCode = dobj.value(QStringLiteral("wmoCode")).toInt();
        d.iconName = dobj.value(QStringLiteral("iconName")).toString(QStringLiteral("weather-clear"));
        d.conditionText = dobj.value(QStringLiteral("conditionText")).toString();
        b.daily.append(d);
    }

    return b;
}

} // namespace PlasmaCast
