#include "SnapshotStore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace PlasmaCast {

QString SnapshotStore::directoryPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
        + QStringLiteral("/plasmacast/snapshots");
}

QString SnapshotStore::filePathForId(const QString &locationId)
{
    QString safe;
    safe.reserve(locationId.size());
    for (const QChar ch : locationId) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('-')) {
            safe.append(ch);
        } else {
            safe.append(QLatin1Char('_'));
        }
    }
    if (safe.isEmpty()) {
        safe = QStringLiteral("default");
    }
    return directoryPath() + QLatin1Char('/') + safe + QStringLiteral(".json");
}

WeatherSnapshot SnapshotStore::load(const QString &locationId)
{
    WeatherSnapshot out;
    if (locationId.isEmpty()) {
        return out;
    }
    QFile f(filePathForId(locationId));
    if (!f.open(QIODevice::ReadOnly)) {
        return out;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        return out;
    }
    const QJsonObject root = doc.object();
    const WeatherBundle bundle = WeatherBundle::fromJson(root.value(QStringLiteral("bundle")).toObject());
    if (!bundle.current.valid) {
        return out;
    }

    out.valid = true;
    out.bundle = bundle;
    if (root.contains(QStringLiteral("usAqi"))) {
        out.usAqi = root.value(QStringLiteral("usAqi")).toInt(-1);
        out.pm25 = root.value(QStringLiteral("pm25")).toDouble(0.0);
    }

    if (root.contains(QStringLiteral("alerts"))) {
        const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
        const QJsonArray alertArr = root.value(QStringLiteral("alerts")).toArray();
        for (const QJsonValue &av : alertArr) {
            const QVariantMap item = av.toObject().toVariantMap();
            const qint64 expSecs = item.value(QStringLiteral("expiresEpoch")).toLongLong();
            if (expSecs > 0 && expSecs < nowSecs) {
                continue;
            }
            if (!item.value(QStringLiteral("event")).toString().isEmpty()) {
                out.alerts.append(item);
            }
        }
    }
    return out;
}

void SnapshotStore::save(const QString &locationId,
                         const WeatherBundle &bundle,
                         int usAqi,
                         double pm25,
                         const QVariantList &alerts)
{
    if (locationId.isEmpty() || !bundle.current.valid) {
        return;
    }
    QDir().mkpath(directoryPath());
    QSaveFile f(filePathForId(locationId));
    if (!f.open(QIODevice::WriteOnly)) {
        return;
    }
    QJsonObject root{
        {QStringLiteral("version"), 1},
        {QStringLiteral("locationId"), locationId},
        {QStringLiteral("bundle"), bundle.toJson()},
        {QStringLiteral("usAqi"), usAqi},
        {QStringLiteral("pm25"), pm25},
        {QStringLiteral("alerts"), QJsonArray::fromVariantList(alerts)},
    };
    f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    f.commit();
}

QHash<QString, CityWeatherSummary> SnapshotStore::loadSavedCitySummaries(const QVector<LocationInfo> &locations)
{
    QHash<QString, CityWeatherSummary> seeded;
    for (const LocationInfo &loc : locations) {
        if (loc.id.isEmpty()) {
            continue;
        }
        QFile f(filePathForId(loc.id));
        if (!f.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
        const QJsonObject bundleObj = root.value(QStringLiteral("bundle")).toObject();
        const CurrentWeather cw = CurrentWeather::fromJson(bundleObj.value(QStringLiteral("current")).toObject());
        if (!cw.valid) {
            continue;
        }
        CityWeatherSummary sum;
        sum.valid = true;
        sum.temperatureC = cw.temperatureC;
        sum.wmoCode = cw.wmoCode;
        sum.isDay = cw.isDay;
        sum.conditionText = cw.conditionText;
        sum.iconName = cw.iconName;
        sum.windSpeedKmh = cw.windSpeedKmh;
        sum.humidity = cw.humidity;
        sum.timezone = bundleObj.value(QStringLiteral("timezone")).toString(loc.timezone);
        seeded.insert(loc.id, sum);
    }
    return seeded;
}

void SnapshotStore::clearAll()
{
    QDir(directoryPath()).removeRecursively();
}

} // namespace PlasmaCast
