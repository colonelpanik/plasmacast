#include "AirQualityService.h"
#include "HttpUtils.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrl>
#include <QUrlQuery>

namespace PlasmaCast {

AirQualityService::AirQualityService(QNetworkAccessManager *nam, QObject *parent)
    : QObject(parent)
    , m_nam(nam)
{
}

QString AirQualityService::currentAqiCategory() const
{
    return WeatherUtils::aqiCategory(m_currentUsAqi);
}

void AirQualityService::setCachedValues(int usAqi, double pm25)
{
    if (usAqi >= 0) {
        m_currentUsAqi = usAqi;
        m_currentPm25 = pm25;
        Q_EMIT aqiChanged();
    }
}

void AirQualityService::fetchForLocation(const LocationInfo &location)
{
    m_activeLocId = location.id;
    QUrl url(QStringLiteral("https://air-quality-api.open-meteo.com/v1/air-quality"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("latitude"), QString::number(location.latitude, 'f', 4));
    q.addQueryItem(QStringLiteral("longitude"), QString::number(location.longitude, 'f', 4));
    q.addQueryItem(QStringLiteral("current"),
                   QStringLiteral("us_aqi,european_aqi,pm2_5,pm10,ozone,nitrogen_dioxide,sulphur_dioxide,"
                                  "alder_pollen,birch_pollen,grass_pollen,mugwort_pollen,olive_pollen,ragweed_pollen"));
    url.setQuery(q);

    QNetworkReply *reply = m_nam->get(HttpUtils::makeRequest(url));
    const QString locId = location.id;
    connect(reply, &QNetworkReply::finished, this, [this, reply, locId]() {
        reply->deleteLater();
        if (m_activeLocId != locId || reply->error() != QNetworkReply::NoError) {
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        const QJsonObject cur = doc.object().value(QStringLiteral("current")).toObject();
        if (!cur.contains(QStringLiteral("us_aqi")) || cur.value(QStringLiteral("us_aqi")).isNull()) {
            return;
        }

        m_currentUsAqi = qRound(cur.value(QStringLiteral("us_aqi")).toDouble(-1.0));
        m_currentPm25 = cur.value(QStringLiteral("pm2_5")).toDouble(0.0);

        auto readOpt = [&cur](const QString &key) -> double {
            const QJsonValue v = cur.value(key);
            return (v.isUndefined() || v.isNull()) ? -1.0 : v.toDouble(-1.0);
        };
        const double alder = readOpt(QStringLiteral("alder_pollen"));
        const double birch = readOpt(QStringLiteral("birch_pollen"));
        const double grass = readOpt(QStringLiteral("grass_pollen"));
        const double mugwort = readOpt(QStringLiteral("mugwort_pollen"));
        const double olive = readOpt(QStringLiteral("olive_pollen"));
        const double ragweed = readOpt(QStringLiteral("ragweed_pollen"));
        const bool hasPollen = (alder >= 0.0 || birch >= 0.0 || grass >= 0.0
                                || mugwort >= 0.0 || olive >= 0.0 || ragweed >= 0.0);

        m_airQualityDetails = QVariantMap{
            {QStringLiteral("valid"), true},
            {QStringLiteral("usAqi"), m_currentUsAqi},
            {QStringLiteral("euAqi"), qRound(cur.value(QStringLiteral("european_aqi")).toDouble(-1.0))},
            {QStringLiteral("category"), WeatherUtils::aqiCategory(m_currentUsAqi)},
            {QStringLiteral("pm25"), m_currentPm25},
            {QStringLiteral("pm10"), cur.value(QStringLiteral("pm10")).toDouble(0.0)},
            {QStringLiteral("ozone"), cur.value(QStringLiteral("ozone")).toDouble(0.0)},
            {QStringLiteral("no2"), cur.value(QStringLiteral("nitrogen_dioxide")).toDouble(0.0)},
            {QStringLiteral("so2"), cur.value(QStringLiteral("sulphur_dioxide")).toDouble(0.0)},
            {QStringLiteral("hasPollen"), hasPollen},
            {QStringLiteral("alder"), alder},
            {QStringLiteral("birch"), birch},
            {QStringLiteral("grass"), grass},
            {QStringLiteral("mugwort"), mugwort},
            {QStringLiteral("olive"), olive},
            {QStringLiteral("ragweed"), ragweed},
        };

        Q_EMIT aqiChanged();
        Q_EMIT aqiUpdatedForSnapshot();
    });
}

} // namespace PlasmaCast
