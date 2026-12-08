#include "GeocodingService.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>

namespace PlasmaCast {

GeocodingService::GeocodingService(QObject *parent)
    : QAbstractListModel(parent)
{
    m_debounceTimer.setSingleShot(true);
    m_debounceTimer.setInterval(300);
    connect(&m_debounceTimer, &QTimer::timeout, this, &GeocodingService::executePendingSearch);
}

void GeocodingService::setNetworkAccessManager(QNetworkAccessManager *nam)
{
    if (m_ownsNam && m_nam) {
        m_nam->deleteLater();
        m_ownsNam = false;
    }
    m_nam = nam;
}

int GeocodingService::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_results.size());
}

QVariant GeocodingService::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_results.size()) {
        return {};
    }

    const LocationInfo &loc = m_results.at(index.row());
    switch (role) {
    case IdRole:
        return loc.id;
    case NameRole:
        return loc.name;
    case RegionRole:
        return loc.region;
    case CountryRole:
        return loc.country;
    case CountryCodeRole:
        return loc.countryCode;
    case LatitudeRole:
        return loc.latitude;
    case LongitudeRole:
        return loc.longitude;
    case TimezoneRole:
        return loc.timezone;
    case DisplayNameRole:
        return loc.displayName();
    case LocationRole:
        return QVariant::fromValue(loc);
    default:
        return {};
    }
}

QHash<int, QByteArray> GeocodingService::roleNames() const
{
    return {
        {IdRole, QByteArrayLiteral("locationId")},
        {NameRole, QByteArrayLiteral("name")},
        {RegionRole, QByteArrayLiteral("region")},
        {CountryRole, QByteArrayLiteral("country")},
        {CountryCodeRole, QByteArrayLiteral("countryCode")},
        {LatitudeRole, QByteArrayLiteral("latitude")},
        {LongitudeRole, QByteArrayLiteral("longitude")},
        {TimezoneRole, QByteArrayLiteral("timezone")},
        {DisplayNameRole, QByteArrayLiteral("displayName")},
        {LocationRole, QByteArrayLiteral("location")},
    };
}

void GeocodingService::search(const QString &query)
{
    const QString trimmed = query.trimmed();
    m_pendingQuery = trimmed;

    if (trimmed.size() < 2) {
        m_debounceTimer.stop();
        clear();
        return;
    }

    m_debounceTimer.start();
}

void GeocodingService::clear()
{
    if (m_activeReply) {
        QNetworkReply *oldReply = m_activeReply;
        m_activeReply = nullptr;
        oldReply->disconnect(this);
        oldReply->abort();
        oldReply->deleteLater();
    }

    if (!m_results.isEmpty()) {
        beginResetModel();
        m_results.clear();
        endResetModel();
        Q_EMIT resultsChanged();
    }

    if (m_loading) {
        m_loading = false;
        Q_EMIT loadingChanged();
    }

    if (!m_errorString.isEmpty()) {
        m_errorString.clear();
        Q_EMIT errorChanged();
    }
}

LocationInfo GeocodingService::locationAt(int index) const
{
    if (index < 0 || index >= m_results.size()) {
        return {};
    }
    return m_results.at(index);
}

void GeocodingService::executePendingSearch()
{
    if (m_pendingQuery.size() < 2) {
        clear();
        return;
    }

    if (!m_nam) {
        m_nam = new QNetworkAccessManager(this);
        m_ownsNam = true;
    }

    if (m_activeReply) {
        QNetworkReply *oldReply = m_activeReply;
        m_activeReply = nullptr;
        oldReply->disconnect(this);
        oldReply->abort();
        oldReply->deleteLater();
    }

    QUrl url(QStringLiteral("https://geocoding-api.open-meteo.com/v1/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("name"), m_pendingQuery);
    q.addQueryItem(QStringLiteral("count"), QStringLiteral("10"));
    q.addQueryItem(QStringLiteral("language"), QStringLiteral("en"));
    q.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                     QNetworkRequest::AlwaysNetwork);

    m_loading = true;
    Q_EMIT loadingChanged();

    QNetworkReply *reply = m_nam->get(req);
    m_activeReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply != m_activeReply) {
            return;
        }
        m_activeReply = nullptr;

        m_loading = false;
        Q_EMIT loadingChanged();

        if (reply->error() == QNetworkReply::OperationCanceledError) {
            return;
        }

        if (reply->error() != QNetworkReply::NoError) {
            const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (httpStatus == 429) {
                m_errorString = QStringLiteral("City search rate limit reached (HTTP 429). Please wait a moment and try again.");
            } else {
                m_errorString = reply->errorString();
            }
            Q_EMIT errorChanged();
            return;
        }

        QString parseErr;
        const QVector<LocationInfo> parsed = parseOpenMeteoGeocodingJson(reply->readAll(), &parseErr);
        if (!parseErr.isEmpty()) {
            m_errorString = parseErr;
            Q_EMIT errorChanged();
            return;
        }

        if (!m_errorString.isEmpty()) {
            m_errorString.clear();
            Q_EMIT errorChanged();
        }

        beginResetModel();
        m_results = parsed;
        endResetModel();
        Q_EMIT resultsChanged();
    });
}

QVector<LocationInfo> GeocodingService::parseOpenMeteoGeocodingJson(const QByteArray &data,
                                                                    QString *errorOut)
{
    QVector<LocationInfo> list;
    QJsonParseError jsonErr;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &jsonErr);
    if (jsonErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid geocoding response: %1").arg(jsonErr.errorString());
        }
        return list;
    }

    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("error")).toBool()) {
        if (errorOut) {
            *errorOut = root.value(QStringLiteral("reason")).toString(
                QStringLiteral("Geocoding request failed"));
        }
        return list;
    }

    const QJsonArray results = root.value(QStringLiteral("results")).toArray();
    for (const QJsonValue &val : results) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        LocationInfo loc;
        loc.id = QString::number(obj.value(QStringLiteral("id")).toInteger());
        loc.name = obj.value(QStringLiteral("name")).toString();
        loc.region = obj.value(QStringLiteral("admin1")).toString();
        loc.country = obj.value(QStringLiteral("country")).toString();
        loc.countryCode = obj.value(QStringLiteral("country_code")).toString();
        loc.latitude = obj.value(QStringLiteral("latitude")).toDouble();
        loc.longitude = obj.value(QStringLiteral("longitude")).toDouble();
        loc.timezone = obj.value(QStringLiteral("timezone")).toString(QStringLiteral("auto"));
        if (loc.isValid()) {
            list.append(loc);
        }
    }
    return list;
}

} // namespace PlasmaCast
