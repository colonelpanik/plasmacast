#include "AlertService.h"
#include "HttpUtils.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrl>
#include <QXmlStreamReader>

namespace PlasmaCast {

AlertService::AlertService(QNetworkAccessManager *nam, QObject *parent)
    : QObject(parent)
    , m_nam(nam)
{
}

void AlertService::setCachedAlerts(const QVariantList &alerts)
{
    if (m_activeAlerts != alerts) {
        m_activeAlerts = alerts;
        Q_EMIT alertsChanged();
    }
}

void AlertService::clearAlerts()
{
    if (!m_activeAlerts.isEmpty()) {
        m_activeAlerts.clear();
        Q_EMIT alertsChanged();
    }
}

QVariantList AlertService::parseNwsAlertsJson(const QByteArray &jsonData)
{
    QVariantList alerts;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonData);
    const QJsonArray features = doc.object().value(QStringLiteral("features")).toArray();
    for (const QJsonValue &fv : features) {
        const QJsonObject props = fv.toObject().value(QStringLiteral("properties")).toObject();
        const QString id = props.value(QStringLiteral("id")).toString();
        const QString event = props.value(QStringLiteral("event")).toString();
        const QString severity = props.value(QStringLiteral("severity")).toString(QStringLiteral("Moderate"));
        const QString headline = props.value(QStringLiteral("headline")).toString(event);
        const QString desc = props.value(QStringLiteral("description")).toString().trimmed();
        const QString area = props.value(QStringLiteral("areaDesc")).toString();
        const QDateTime expires = QDateTime::fromString(
            props.value(QStringLiteral("expires")).toString(), Qt::ISODate);
        if (event.isEmpty()) {
            continue;
        }
        alerts.append(QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("event"), event},
            {QStringLiteral("severity"), severity},
            {QStringLiteral("headline"), headline},
            {QStringLiteral("area"), area},
            {QStringLiteral("expiresEpoch"), expires.isValid() ? expires.toSecsSinceEpoch() : 0},
            {QStringLiteral("expiresLabel"),
             expires.isValid() ? expires.toLocalTime().toString(QStringLiteral("ddd HH:mm")) : QString()},
            {QStringLiteral("description"), desc.left(600)},
            {QStringLiteral("source"), QStringLiteral("NOAA NWS")},
        });
        if (alerts.size() >= 6) {
            break;
        }
    }
    return alerts;
}

QVariantList AlertService::parseEcccAlertsJson(
    const QByteArray &jsonData, const QString &fallbackArea, bool use12h)
{
    QVariantList alerts;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonData);
    const QJsonArray features = doc.object().value(QStringLiteral("features")).toArray();
    QSet<QString> seen;
    for (const QJsonValue &fv : features) {
        const QJsonObject fobj = fv.toObject();
        const QJsonObject props = fobj.value(QStringLiteral("properties")).toObject();
        const QString id = fobj.value(QStringLiteral("id")).toString();
        QString event = props.value(QStringLiteral("alert_name_en")).toString().trimmed();
        if (event.isEmpty()) {
            event = props.value(QStringLiteral("alert_short_name_en")).toString().trimmed();
        }
        if (event.isEmpty()) {
            continue;
        }
        event[0] = event[0].toUpper();

        const QString alertType = props.value(QStringLiteral("alert_type")).toString().toLower();
        QString severity = QStringLiteral("Moderate");
        if (alertType == QStringLiteral("warning")) {
            severity = QStringLiteral("Severe");
        } else if (alertType == QStringLiteral("watch")) {
            severity = QStringLiteral("Moderate");
        } else if (alertType == QStringLiteral("advisory") || alertType == QStringLiteral("statement")) {
            severity = QStringLiteral("Minor");
        }

        const QString area = props.value(QStringLiteral("area_name_en")).toString(
            props.value(QStringLiteral("feature_name_en")).toString(fallbackArea));
        const QString dedup = event + QLatin1Char('|') + area;
        if (seen.contains(dedup)) {
            continue;
        }
        seen.insert(dedup);

        const QDateTime expires = QDateTime::fromString(
            props.value(QStringLiteral("expiration_datetime")).toString(), Qt::ISODate);
        const QString expLabel = expires.isValid()
            ? (expires.toLocalTime().toString(QStringLiteral("ddd "))
               + WeatherUtils::formatClock(expires.toLocalTime(), use12h, true))
            : QString();

        alerts.append(QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("event"), event},
            {QStringLiteral("severity"), severity},
            {QStringLiteral("headline"), event},
            {QStringLiteral("area"), area},
            {QStringLiteral("expiresEpoch"), expires.isValid() ? expires.toSecsSinceEpoch() : 0},
            {QStringLiteral("expiresLabel"), expLabel},
            {QStringLiteral("description"), props.value(QStringLiteral("alert_text_en")).toString().trimmed().left(600)},
            {QStringLiteral("source"), QStringLiteral("Environment Canada")},
        });
        if (alerts.size() >= 6) {
            break;
        }
    }
    return alerts;
}

void AlertService::notifySevereAlerts(const QVariantList &alerts,
                                      const QString &locName,
                                      bool notificationsEnabled)
{
    if (!notificationsEnabled) {
        return;
    }
    for (const QVariant &v : alerts) {
        const QVariantMap item = v.toMap();
        const QString sev = item.value(QStringLiteral("severity")).toString();
        const QString id = item.value(QStringLiteral("id")).toString();
        if ((sev == QStringLiteral("Extreme") || sev == QStringLiteral("Severe"))
            && !id.isEmpty() && !m_notifiedAlertIds.contains(id)) {
            m_notifiedAlertIds.insert(id);
            const QString event = item.value(QStringLiteral("event")).toString();
            const QString headline = item.value(QStringLiteral("headline")).toString();
            const QString area = item.value(QStringLiteral("area")).toString();
            const QString body = (!area.isEmpty() && !headline.contains(area))
                ? QStringLiteral("%1 (%2)").arg(headline, area)
                : headline;
            sendDesktopNotification(
                QStringLiteral("%1 — %2").arg(locName, event),
                body,
                sev == QStringLiteral("Extreme"));
        }
    }
}

void AlertService::sendDesktopNotification(const QString &title, const QString &body, bool urgent)
{
    QDBusInterface iface(QStringLiteral("org.freedesktop.Notifications"),
                         QStringLiteral("/org/freedesktop/Notifications"),
                         QStringLiteral("org.freedesktop.Notifications"),
                         QDBusConnection::sessionBus());
    if (!iface.isValid()) {
        return;
    }
    QVariantMap hints;
    hints.insert(QStringLiteral("urgency"), static_cast<uchar>(urgent ? 2 : 1));
    hints.insert(QStringLiteral("desktop-entry"), QStringLiteral("org.colonelpanik.plasmacast"));
    iface.asyncCall(QStringLiteral("Notify"),
                    QStringLiteral("PlasmaCast"),
                    static_cast<uint>(0),
                    QStringLiteral("weather-storm"),
                    title,
                    body,
                    QStringList{},
                    hints,
                    urgent ? 12000 : 7000);
}

void AlertService::fetchForLocation(const LocationInfo &location,
                                    bool use12HourClock,
                                    bool notificationsEnabled)
{
    m_activeLocId = location.id;
    const QString cc = location.countryCode.trimmed().toUpper();
    const QString locId = location.id;
    const QString locName = location.name;

    // 1. Official NOAA NWS Active Alerts API for US / Puerto Rico
    if (cc == QStringLiteral("US") || cc == QStringLiteral("PR")) {
        const QUrl url(QStringLiteral("https://api.weather.gov/alerts/active?point=%1,%2")
                           .arg(location.latitude, 0, 'f', 4)
                           .arg(location.longitude, 0, 'f', 4));
        QNetworkRequest req = HttpUtils::makeRequest(url);
        req.setRawHeader("Accept", "application/geo+json");
        QNetworkReply *reply = m_nam->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, locId, locName, notificationsEnabled]() {
            reply->deleteLater();
            if (m_activeLocId != locId || reply->error() != QNetworkReply::NoError) {
                return;
            }
            const QVariantList alerts = parseNwsAlertsJson(reply->readAll());
            notifySevereAlerts(alerts, locName, notificationsEnabled);
            m_activeAlerts = alerts;
            Q_EMIT alertsChanged();
            Q_EMIT alertsPersistRequested();
        });
        return;
    }

    // 2. Official Environment and Climate Change Canada (ECCC) MSC GeoMet Alerts API
    if (cc == QStringLiteral("CA")) {
        const double dLat = 0.05;
        const double dLon = 0.08;
        const QUrl url(QStringLiteral("https://api.weather.gc.ca/collections/weather-alerts/items"
                                      "?f=json&skipGeometry=true&limit=6&bbox=%1,%2,%3,%4")
                           .arg(location.longitude - dLon, 0, 'f', 4)
                           .arg(location.latitude - dLat, 0, 'f', 4)
                           .arg(location.longitude + dLon, 0, 'f', 4)
                           .arg(location.latitude + dLat, 0, 'f', 4));
        QNetworkReply *reply = m_nam->get(HttpUtils::makeRequest(url));
        connect(reply, &QNetworkReply::finished, this, [this, reply, locId, locName, use12HourClock, notificationsEnabled]() {
            reply->deleteLater();
            if (m_activeLocId != locId || reply->error() != QNetworkReply::NoError) {
                return;
            }
            const QVariantList alerts = parseEcccAlertsJson(reply->readAll(), locName, use12HourClock);
            notifySevereAlerts(alerts, locName, notificationsEnabled);
            m_activeAlerts = alerts;
            Q_EMIT alertsChanged();
            Q_EMIT alertsPersistRequested();
        });
        return;
    }

    // 3. Official Meteoalarm / EUMETNET CAP Atom feeds for European countries
    static const QHash<QString, QString> meteoalarmSlugs = {
        {QStringLiteral("AT"), QStringLiteral("austria")},
        {QStringLiteral("BE"), QStringLiteral("belgium")},
        {QStringLiteral("BG"), QStringLiteral("bulgaria")},
        {QStringLiteral("CH"), QStringLiteral("switzerland")},
        {QStringLiteral("CY"), QStringLiteral("cyprus")},
        {QStringLiteral("CZ"), QStringLiteral("czechia")},
        {QStringLiteral("DE"), QStringLiteral("germany")},
        {QStringLiteral("DK"), QStringLiteral("denmark")},
        {QStringLiteral("EE"), QStringLiteral("estonia")},
        {QStringLiteral("ES"), QStringLiteral("spain")},
        {QStringLiteral("FI"), QStringLiteral("finland")},
        {QStringLiteral("FR"), QStringLiteral("france")},
        {QStringLiteral("GB"), QStringLiteral("united-kingdom")},
        {QStringLiteral("GR"), QStringLiteral("greece")},
        {QStringLiteral("HR"), QStringLiteral("croatia")},
        {QStringLiteral("HU"), QStringLiteral("hungary")},
        {QStringLiteral("IE"), QStringLiteral("ireland")},
        {QStringLiteral("IS"), QStringLiteral("iceland")},
        {QStringLiteral("IT"), QStringLiteral("italy")},
        {QStringLiteral("LT"), QStringLiteral("lithuania")},
        {QStringLiteral("LU"), QStringLiteral("luxembourg")},
        {QStringLiteral("LV"), QStringLiteral("latvia")},
        {QStringLiteral("NL"), QStringLiteral("netherlands")},
        {QStringLiteral("NO"), QStringLiteral("norway")},
        {QStringLiteral("PL"), QStringLiteral("poland")},
        {QStringLiteral("PT"), QStringLiteral("portugal")},
        {QStringLiteral("RO"), QStringLiteral("romania")},
        {QStringLiteral("RS"), QStringLiteral("serbia")},
        {QStringLiteral("SE"), QStringLiteral("sweden")},
        {QStringLiteral("SI"), QStringLiteral("slovenia")},
        {QStringLiteral("SK"), QStringLiteral("slovakia")},
        {QStringLiteral("UA"), QStringLiteral("ukraine")},
    };

    const QString slug = meteoalarmSlugs.value(cc);
    if (slug.isEmpty()) {
        clearAlerts();
        return;
    }

    const QUrl url(QStringLiteral("https://feeds.meteoalarm.org/feeds/meteoalarm-legacy-atom-%1").arg(slug));
    QNetworkReply *reply = m_nam->get(HttpUtils::makeRequest(url));
    const QString cityLower = location.name.toLower();
    const QString regionLower = location.region.toLower();
    connect(reply, &QNetworkReply::finished, this, [this, reply, locId, locName, cityLower, regionLower, notificationsEnabled]() {
        reply->deleteLater();
        if (m_activeLocId != locId || reply->error() != QNetworkReply::NoError) {
            return;
        }

        QXmlStreamReader xml(reply->readAll());
        QVariantList matchedAlerts;
        QVariantList nationalSevere;
        QSet<QString> seenKeys;

        bool inEntry = false;
        QString id, title, event, severity, area, expiresStr, summary, capHref;
        const QDateTime nowUtc = QDateTime::currentDateTimeUtc();

        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isStartElement()) {
                const QString name = xml.name().toString();
                if (name == QStringLiteral("entry")) {
                    inEntry = true;
                    id.clear();
                    title.clear();
                    event.clear();
                    severity.clear();
                    area.clear();
                    expiresStr.clear();
                    summary.clear();
                    capHref.clear();
                } else if (inEntry) {
                    if (name == QStringLiteral("id")) id = xml.readElementText().trimmed();
                    else if (name == QStringLiteral("title")) title = xml.readElementText().trimmed();
                    else if (name == QStringLiteral("event")) event = xml.readElementText().trimmed();
                    else if (name == QStringLiteral("severity")) severity = xml.readElementText().trimmed();
                    else if (name == QStringLiteral("areaDesc")) area = xml.readElementText().trimmed();
                    else if (name == QStringLiteral("expires")) expiresStr = xml.readElementText().trimmed();
                    else if (name == QStringLiteral("summary")) summary = xml.readElementText().trimmed();
                    else if (name == QStringLiteral("link")) {
                        const auto attrs = xml.attributes();
                        if (attrs.value(QStringLiteral("type")) == QStringLiteral("application/cap+xml")) {
                            capHref = attrs.value(QStringLiteral("href")).toString().trimmed();
                        }
                    }
                }
            } else if (xml.isEndElement() && xml.name().toString() == QStringLiteral("entry") && inEntry) {
                inEntry = false;
                const QDateTime expires = QDateTime::fromString(expiresStr, Qt::ISODate);
                if (expires.isValid() && expires < nowUtc) {
                    continue;
                }
                const QString effEvent = event.isEmpty() ? title : event;
                if (effEvent.isEmpty()) {
                    continue;
                }
                const QString areaLow = area.toLower();
                const bool matchesArea = (!cityLower.isEmpty() && areaLow.contains(cityLower))
                    || (!regionLower.isEmpty() && areaLow.contains(regionLower));
                const bool isHighSev = (severity == QStringLiteral("Extreme") || severity == QStringLiteral("Severe"));
                const QString dedup = effEvent + QLatin1Char('|') + area;
                if (seenKeys.contains(dedup)) {
                    continue;
                }
                seenKeys.insert(dedup);

                const QVariantMap item{
                    {QStringLiteral("id"), id},
                    {QStringLiteral("event"), effEvent},
                    {QStringLiteral("severity"), severity.isEmpty() ? QStringLiteral("Moderate") : severity},
                    {QStringLiteral("headline"), title.isEmpty() ? effEvent : title},
                    {QStringLiteral("area"), area},
                    {QStringLiteral("expiresEpoch"), expires.isValid() ? expires.toSecsSinceEpoch() : 0},
                    {QStringLiteral("expiresLabel"),
                     expires.isValid() ? expires.toLocalTime().toString(QStringLiteral("ddd HH:mm")) : QString()},
                    {QStringLiteral("description"), summary.left(500)},
                    {QStringLiteral("capUrl"), capHref},
                    {QStringLiteral("source"), QStringLiteral("Meteoalarm")},
                };

                if (matchesArea) {
                    matchedAlerts.append(item);
                } else if (isHighSev && nationalSevere.size() < 3) {
                    nationalSevere.append(item);
                }
            }
        }

        notifySevereAlerts(matchedAlerts, locName, notificationsEnabled);

        QHash<QString, QVariantMap> prevById;
        for (const QVariant &v : std::as_const(m_activeAlerts)) {
            const QVariantMap pm = v.toMap();
            const QString pid = pm.value(QStringLiteral("id")).toString();
            if (!pid.isEmpty()) {
                prevById.insert(pid, pm);
            }
        }

        QVariantList selected = !matchedAlerts.isEmpty() ? matchedAlerts.mid(0, 5) : nationalSevere.mid(0, 2);
        QSet<QString> capUrlsToFetch;
        for (int i = 0; i < selected.size(); ++i) {
            QVariantMap item = selected.at(i).toMap();
            const QString itemId = item.value(QStringLiteral("id")).toString();
            if (item.value(QStringLiteral("description")).toString().isEmpty() && prevById.contains(itemId)) {
                const QVariantMap prev = prevById.value(itemId);
                if (!prev.value(QStringLiteral("description")).toString().isEmpty()) {
                    item.insert(QStringLiteral("description"), prev.value(QStringLiteral("description")));
                    item.insert(QStringLiteral("source"), prev.value(QStringLiteral("source")));
                    selected[i] = item;
                }
            }
            const QString capUrl = item.value(QStringLiteral("capUrl")).toString();
            if (!capUrl.isEmpty() && item.value(QStringLiteral("description")).toString().isEmpty()) {
                capUrlsToFetch.insert(capUrl);
            }
        }

        m_activeAlerts = selected;
        Q_EMIT alertsChanged();
        Q_EMIT alertsPersistRequested();

        for (const QString &capUrl : std::as_const(capUrlsToFetch)) {
            enrichMeteoalarmCapDetails(locId, capUrl);
        }
    });
}

void AlertService::enrichMeteoalarmCapDetails(const QString &locId, const QString &capUrl)
{
    if (capUrl.isEmpty()) {
        return;
    }
    QNetworkReply *reply = m_nam->get(HttpUtils::makeRequest(QUrl(capUrl)));
    connect(reply, &QNetworkReply::finished, this, [this, reply, locId, capUrl]() {
        reply->deleteLater();
        if (m_activeLocId != locId || reply->error() != QNetworkReply::NoError) {
            return;
        }

        QXmlStreamReader xml(reply->readAll());
        QString bestDesc;
        QString bestSender;
        bool bestIsEnglish = false;

        bool inInfo = false;
        QString lang, desc, instr, sender;
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isStartElement()) {
                const QString name = xml.name().toString();
                if (name == QStringLiteral("info")) {
                    inInfo = true;
                    lang.clear();
                    desc.clear();
                    instr.clear();
                    sender.clear();
                } else if (inInfo) {
                    if (name == QStringLiteral("language")) lang = xml.readElementText().trimmed().toLower();
                    else if (name == QStringLiteral("description")) desc = xml.readElementText().trimmed();
                    else if (name == QStringLiteral("instruction")) instr = xml.readElementText().trimmed();
                    else if (name == QStringLiteral("senderName")) sender = xml.readElementText().trimmed();
                }
            } else if (xml.isEndElement() && xml.name().toString() == QStringLiteral("info") && inInfo) {
                inInfo = false;
                QString full = desc;
                if (!instr.isEmpty()) {
                    full = full.isEmpty() ? instr : (full + QStringLiteral(" ") + instr);
                }
                if (full.isEmpty()) {
                    continue;
                }
                const bool isEn = lang.startsWith(QStringLiteral("en"));
                if (bestDesc.isEmpty() || (isEn && !bestIsEnglish)) {
                    bestDesc = full.left(600);
                    bestSender = sender;
                    bestIsEnglish = isEn;
                }
            }
        }

        if (bestDesc.isEmpty()) {
            return;
        }

        bool changed = false;
        for (int i = 0; i < m_activeAlerts.size(); ++i) {
            QVariantMap item = m_activeAlerts.at(i).toMap();
            if (item.value(QStringLiteral("capUrl")).toString() == capUrl) {
                item.insert(QStringLiteral("description"), bestDesc);
                if (!bestSender.isEmpty()) {
                    item.insert(QStringLiteral("source"),
                                QStringLiteral("%1 • Meteoalarm").arg(bestSender));
                }
                m_activeAlerts[i] = item;
                changed = true;
            }
        }
        if (changed) {
            Q_EMIT alertsChanged();
            Q_EMIT alertsPersistRequested();
        }
    });
}

} // namespace PlasmaCast
