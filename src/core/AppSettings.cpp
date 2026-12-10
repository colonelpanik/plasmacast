#include "AppSettings.h"

#include <KConfigGroup>
#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>

namespace PlasmaCast {

AppSettings::AppSettings(QObject *parent)
    : QObject(parent)
    , m_config(KSharedConfig::openConfig(QStringLiteral("plasmacastrc")))
    , m_watcher(KConfigWatcher::create(m_config))
{
    loadFromConfig();

    connect(m_watcher.data(),
            &KConfigWatcher::configChanged,
            this,
            [this](const KConfigGroup &, const QByteArrayList &) {
                m_config->reparseConfiguration();
                loadFromConfig();
                Q_EMIT settingsChanged();
                Q_EMIT locationsChanged();
            });
}

void AppSettings::loadFromConfig()
{
    KConfigGroup general = m_config->group(QStringLiteral("General"));
    m_unitSystem = general.readEntry(QStringLiteral("unitSystem"), QStringLiteral("metric"));
    m_refreshIntervalMinutes = std::clamp(
        general.readEntry(QStringLiteral("refreshIntervalMinutes"), 30), 5, 120);
    m_weatherProvider = general.readEntry(QStringLiteral("weatherProvider"),
                                          QStringLiteral("open-meteo"));
    m_radarSource = general.readEntry(QStringLiteral("radarSource"), QStringLiteral("auto"));
    m_owmMapLayer = general.readEntry(QStringLiteral("owmMapLayer"),
                                      QStringLiteral("precipitation_new"));
    m_useOwmMapOverlays = general.readEntry(QStringLiteral("useOwmMapOverlays"), false);
    m_mapTheme = general.readEntry(QStringLiteral("mapTheme"), QStringLiteral("auto"));
    m_notificationsEnabled = general.readEntry(QStringLiteral("notificationsEnabled"), true);
    m_use12HourClock = general.readEntry(QStringLiteral("use12HourClock"), false);
    m_lastMapZoom = std::clamp(general.readEntry(QStringLiteral("lastMapZoom"), 6.0), 2.0, 13.0);
    m_lastMapOpacity = std::clamp(general.readEntry(QStringLiteral("lastMapOpacity"), 0.76), 0.2, 1.0);
    m_lastMapLayer = general.readEntry(QStringLiteral("lastMapLayer"), QStringLiteral("radar"));

    m_locationRadarOverrides.clear();
    const QString overridesJson = general.readEntry(QStringLiteral("locationRadarOverridesJson"),
                                                    QString());
    if (!overridesJson.isEmpty()) {
        const QJsonDocument ovDoc = QJsonDocument::fromJson(overridesJson.toUtf8());
        if (ovDoc.isObject()) {
            const QJsonObject obj = ovDoc.object();
            for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
                if (it.value().isString() && !it.value().toString().isEmpty()) {
                    m_locationRadarOverrides.insert(it.key(), it.value().toString());
                }
            }
        }
    }

    KConfigGroup locGroup = m_config->group(QStringLiteral("Locations"));
    const bool initialized = locGroup.readEntry(QStringLiteral("initialized"), false);
    const QString rawJson = locGroup.readEntry(QStringLiteral("savedLocationsJson"), QString());

    m_locations.clear();
    if (!rawJson.isEmpty()) {
        const QJsonDocument doc = QJsonDocument::fromJson(rawJson.toUtf8());
        if (doc.isArray()) {
            const QJsonArray arr = doc.array();
            for (const QJsonValue &val : arr) {
                if (val.isObject()) {
                    const LocationInfo loc = LocationInfo::fromJson(val.toObject());
                    if (loc.isValid()) {
                        m_locations.append(loc);
                    }
                }
            }
        }
    }

    if (!initialized && m_locations.isEmpty()) {
        LocationInfo starter;
        starter.id = QStringLiteral("5128581");
        starter.name = QStringLiteral("New York");
        starter.region = QStringLiteral("New York");
        starter.country = QStringLiteral("United States");
        starter.countryCode = QStringLiteral("US");
        starter.latitude = 40.71427;
        starter.longitude = -74.00597;
        starter.timezone = QStringLiteral("America/New_York");
        m_locations.append(starter);
        m_activeLocationIndex = 0;
        locGroup.writeEntry(QStringLiteral("initialized"), true);
        saveLocations();
    } else {
        const int savedIdx = locGroup.readEntry(QStringLiteral("activeIndex"), 0);
        if (m_locations.isEmpty()) {
            m_activeLocationIndex = -1;
        } else {
            m_activeLocationIndex = std::clamp(savedIdx, 0, static_cast<int>(m_locations.size()) - 1);
        }
    }
}

void AppSettings::saveSettings()
{
    KConfigGroup general = m_config->group(QStringLiteral("General"));
    general.writeEntry(QStringLiteral("unitSystem"), m_unitSystem);
    general.writeEntry(QStringLiteral("refreshIntervalMinutes"), m_refreshIntervalMinutes);
    general.writeEntry(QStringLiteral("weatherProvider"), m_weatherProvider);
    general.writeEntry(QStringLiteral("radarSource"), m_radarSource);
    general.writeEntry(QStringLiteral("owmMapLayer"), m_owmMapLayer);
    general.writeEntry(QStringLiteral("useOwmMapOverlays"), m_useOwmMapOverlays);
    general.writeEntry(QStringLiteral("mapTheme"), m_mapTheme);
    general.writeEntry(QStringLiteral("notificationsEnabled"), m_notificationsEnabled);
    general.writeEntry(QStringLiteral("use12HourClock"), m_use12HourClock);
    general.writeEntry(QStringLiteral("lastMapZoom"), m_lastMapZoom);
    general.writeEntry(QStringLiteral("lastMapOpacity"), m_lastMapOpacity);
    general.writeEntry(QStringLiteral("lastMapLayer"), m_lastMapLayer);
    QJsonObject ovObj;
    for (auto it = m_locationRadarOverrides.constBegin(); it != m_locationRadarOverrides.constEnd(); ++it) {
        ovObj.insert(it.key(), it.value());
    }
    general.writeEntry(QStringLiteral("locationRadarOverridesJson"),
                       QString::fromUtf8(QJsonDocument(ovObj).toJson(QJsonDocument::Compact)));
    m_config->sync();
}

void AppSettings::saveLocations()
{
    QJsonArray arr;
    for (const LocationInfo &loc : m_locations) {
        arr.append(loc.toJson());
    }
    KConfigGroup locGroup = m_config->group(QStringLiteral("Locations"));
    locGroup.writeEntry(QStringLiteral("initialized"), true);
    locGroup.writeEntry(QStringLiteral("savedLocationsJson"),
                        QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
    locGroup.writeEntry(QStringLiteral("activeIndex"), m_activeLocationIndex);
    m_config->sync();
}

void AppSettings::setUnitSystem(const QString &unitSystem)
{
    const QString normalized = (unitSystem == QStringLiteral("imperial"))
        ? QStringLiteral("imperial")
        : QStringLiteral("metric");
    if (m_unitSystem == normalized) {
        return;
    }
    m_unitSystem = normalized;
    saveSettings();
    Q_EMIT settingsChanged();
}

void AppSettings::setRefreshIntervalMinutes(int minutes)
{
    const int clamped = std::clamp(minutes, 5, 120);
    if (m_refreshIntervalMinutes == clamped) {
        return;
    }
    m_refreshIntervalMinutes = clamped;
    saveSettings();
    Q_EMIT settingsChanged();
}

void AppSettings::setWeatherProvider(const QString &provider)
{
    if (m_weatherProvider == provider || provider.isEmpty()) {
        return;
    }
    m_weatherProvider = provider;
    saveSettings();
    Q_EMIT settingsChanged();
}

void AppSettings::setRadarSource(const QString &source)
{
    if (m_radarSource == source || source.isEmpty()) {
        return;
    }
    m_radarSource = source;
    saveSettings();
    Q_EMIT settingsChanged();
}

void AppSettings::setOwmMapLayer(const QString &layer)
{
    if (m_owmMapLayer == layer || layer.isEmpty()) {
        return;
    }
    m_owmMapLayer = layer;
    saveSettings();
    Q_EMIT settingsChanged();
}

void AppSettings::setUseOwmMapOverlays(bool enabled)
{
    if (m_useOwmMapOverlays == enabled) {
        return;
    }
    m_useOwmMapOverlays = enabled;
    saveSettings();
    Q_EMIT settingsChanged();
}

void AppSettings::setMapTheme(const QString &theme)
{
    if (m_mapTheme == theme || theme.isEmpty()) {
        return;
    }
    m_mapTheme = theme;
    saveSettings();
    Q_EMIT settingsChanged();
}

void AppSettings::setNotificationsEnabled(bool enabled)
{
    if (m_notificationsEnabled == enabled) {
        return;
    }
    m_notificationsEnabled = enabled;
    saveSettings();
    Q_EMIT settingsChanged();
}

void AppSettings::setUse12HourClock(bool use12h)
{
    if (m_use12HourClock == use12h) {
        return;
    }
    m_use12HourClock = use12h;
    saveSettings();
    Q_EMIT settingsChanged();
}

void AppSettings::setLastMapZoom(double zoom)
{
    const double clamped = std::clamp(zoom, 2.0, 13.0);
    if (qAbs(m_lastMapZoom - clamped) < 0.01) {
        return;
    }
    m_lastMapZoom = clamped;
    saveSettings();
    Q_EMIT mapStateChanged();
}

void AppSettings::setLastMapOpacity(double opacity)
{
    const double clamped = std::clamp(opacity, 0.2, 1.0);
    if (qAbs(m_lastMapOpacity - clamped) < 0.005) {
        return;
    }
    m_lastMapOpacity = clamped;
    saveSettings();
    Q_EMIT mapStateChanged();
}

void AppSettings::setLastMapLayer(const QString &layer)
{
    const QString trimmed = layer.trimmed();
    if (trimmed.isEmpty() || m_lastMapLayer == trimmed) {
        return;
    }
    m_lastMapLayer = trimmed;
    saveSettings();
    Q_EMIT mapStateChanged();
}

LocationInfo AppSettings::activeLocation() const
{
    if (m_activeLocationIndex >= 0 && m_activeLocationIndex < m_locations.size()) {
        return m_locations.at(m_activeLocationIndex);
    }
    return LocationInfo{};
}

void AppSettings::setActiveLocationIndex(int index)
{
    if (m_locations.isEmpty()) {
        return;
    }
    const int clamped = std::clamp(index, 0, static_cast<int>(m_locations.size()) - 1);
    if (m_activeLocationIndex == clamped) {
        return;
    }
    m_activeLocationIndex = clamped;
    saveLocations();
    Q_EMIT locationsChanged();
}

bool AppSettings::addLocation(const LocationInfo &location, bool makeActive)
{
    if (!location.isValid()) {
        return false;
    }
    for (int i = 0; i < m_locations.size(); ++i) {
        if (m_locations.at(i) == location) {
            if (makeActive) {
                setActiveLocationIndex(i);
            }
            return false;
        }
    }
    m_locations.append(location);
    if (makeActive || m_activeLocationIndex < 0) {
        m_activeLocationIndex = static_cast<int>(m_locations.size()) - 1;
    }
    saveLocations();
    Q_EMIT locationsChanged();
    return true;
}

void AppSettings::removeLocation(int index)
{
    if (index < 0 || index >= m_locations.size()) {
        return;
    }
    m_locations.removeAt(index);
    if (m_locations.isEmpty()) {
        m_activeLocationIndex = -1;
    } else if (m_activeLocationIndex >= m_locations.size()) {
        m_activeLocationIndex = static_cast<int>(m_locations.size()) - 1;
    } else if (index < m_activeLocationIndex) {
        --m_activeLocationIndex;
    }
    saveLocations();
    Q_EMIT locationsChanged();
}

bool AppSettings::moveLocation(int fromIndex, int toIndex)
{
    const int n = static_cast<int>(m_locations.size());
    if (fromIndex < 0 || fromIndex >= n || toIndex < 0 || toIndex >= n || fromIndex == toIndex) {
        return false;
    }
    const LocationInfo item = m_locations.takeAt(fromIndex);
    m_locations.insert(toIndex, item);

    if (m_activeLocationIndex == fromIndex) {
        m_activeLocationIndex = toIndex;
    } else if (fromIndex < m_activeLocationIndex && toIndex >= m_activeLocationIndex) {
        --m_activeLocationIndex;
    } else if (fromIndex > m_activeLocationIndex && toIndex <= m_activeLocationIndex) {
        ++m_activeLocationIndex;
    }

    saveLocations();
    Q_EMIT locationsChanged();
    return true;
}

QString AppSettings::radarOverrideForLocation(const QString &locationId) const
{
    if (locationId.isEmpty()) {
        return {};
    }
    return m_locationRadarOverrides.value(locationId);
}

void AppSettings::setRadarOverrideForLocation(const QString &locationId, const QString &source)
{
    if (locationId.isEmpty()) {
        return;
    }
    const QString trimmed = source.trimmed();
    if (trimmed.isEmpty() || trimmed == QStringLiteral("auto")) {
        if (!m_locationRadarOverrides.contains(locationId)) {
            return;
        }
        m_locationRadarOverrides.remove(locationId);
    } else {
        if (m_locationRadarOverrides.value(locationId) == trimmed) {
            return;
        }
        m_locationRadarOverrides.insert(locationId, trimmed);
    }
    saveSettings();
    Q_EMIT settingsChanged();
}

} // namespace PlasmaCast
