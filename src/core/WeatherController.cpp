#include "WeatherController.h"
#include "OpenMeteoProvider.h"
#include "OpenWeatherMapProvider.h"
#include "TileCache.h"
#include "TileImageProvider.h"

#include <QDBusInterface>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimeZone>
#include <QUrl>
#include <QUrlQuery>
#include <QXmlStreamReader>
#include <QtMath>
#include <algorithm>

namespace PlasmaCast {

WeatherController::WeatherController(QObject *parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_diskCache(new QNetworkDiskCache(this))
    , m_settings(new AppSettings(this))
    , m_secrets(new SecretStore(this))
    , m_geocoding(new GeocodingService(this))
    , m_savedLocations(new SavedLocationsModel(this))
    , m_hourlyModel(new HourlyForecastModel(this))
    , m_dailyModel(new DailyForecastModel(this))
    , m_radarModel(new RadarTimelineModel(m_nam, this))
    , m_openMeteo(new OpenMeteoProvider(m_nam, this))
    , m_owm(new OpenWeatherMapProvider(m_nam, this))
{
    const QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
        + QStringLiteral("/plasmacast-http");
    QDir().mkpath(cacheDir);
    m_diskCache->setCacheDirectory(cacheDir);
    m_diskCache->setMaximumCacheSize(32 * 1024 * 1024);
    m_nam->setCache(m_diskCache);
    m_geocoding->setNetworkAccessManager(m_nam);

    connect(m_settings, &AppSettings::locationsChanged, this, [this]() {
        syncModelsFromSettings();
        syncRadarSourceForActiveCity();
        Q_EMIT activeLocationChanged();
        Q_EMIT savedCityPinsChanged();
        const LocationInfo loc = m_settings->activeLocation();
        if (loc.isValid() && !(loc == m_lastFetchedLocation)) {
            m_minutely15Precip.clear();
            m_hasMinutely15Precip = false;
            m_minutely15Summary.clear();
            Q_EMIT minutely15Changed();
            const bool hadModels = !m_modelComparisonData.isEmpty();
            m_modelComparisonData.clear();
            m_modelComparisonLocId.clear();
            Q_EMIT modelComparisonChanged();
            if (!m_activeAlerts.isEmpty()) {
                m_activeAlerts.clear();
                Q_EMIT alertsChanged();
            }
            loadCachedSnapshot(loc);
            refreshWeather();
            if (hadModels) {
                fetchModelComparison();
            }
        }
        refreshSavedCitySummaries();
    });

    connect(m_settings, &AppSettings::settingsChanged, this, [this]() {
        m_hourlyModel->setImperial(m_settings->isImperial());
        m_hourlyModel->setUse12HourClock(m_settings->use12HourClock());
        m_dailyModel->setImperial(m_settings->isImperial());
        m_dailyModel->setUse12HourClock(m_settings->use12HourClock());
        m_savedLocations->setImperial(m_settings->isImperial());
        m_savedLocations->setUse12HourClock(m_settings->use12HourClock());
        m_radarModel->setOwmLayer(m_settings->owmMapLayer());
        syncRadarSourceForActiveCity();
        updateRefreshTimer();
        Q_EMIT weatherChanged();
        Q_EMIT savedCityPinsChanged();
        refreshWeather();
        if (!m_modelComparisonData.isEmpty()) {
            fetchModelComparison();
        }
    });

    connect(m_secrets, &SecretStore::keysChanged, this, [this]() {
        m_radarModel->setOwmApiKey(m_secrets->openWeatherMapApiKey());
        syncRadarSourceForActiveCity();
        Q_EMIT secretsUpdated();
        if (m_settings->weatherProvider() == QStringLiteral("openweathermap")
            && !m_secrets->openWeatherMapApiKey().isEmpty()) {
            refreshWeather();
        }
    });

    connect(&m_refreshTimer, &QTimer::timeout, this, &WeatherController::refreshAll);

    // Keep saved city local clocks accurate every 30s
    m_clockTimer.setInterval(30 * 1000);
    connect(&m_clockTimer, &QTimer::timeout, this, [this]() {
        m_savedLocations->refreshLocalTimes();
        Q_EMIT savedCityPinsChanged();
    });
    m_clockTimer.start();

    syncModelsFromSettings();
    m_hourlyModel->setImperial(m_settings->isImperial());
    m_hourlyModel->setUse12HourClock(m_settings->use12HourClock());
    m_dailyModel->setImperial(m_settings->isImperial());
    m_dailyModel->setUse12HourClock(m_settings->use12HourClock());
    m_savedLocations->setImperial(m_settings->isImperial());
    m_savedLocations->setUse12HourClock(m_settings->use12HourClock());
    m_radarModel->setOwmApiKey(m_secrets->openWeatherMapApiKey());
    m_radarModel->setOwmLayer(m_settings->owmMapLayer());
    syncRadarSourceForActiveCity();
    m_radarModel->refresh();

    // Instant 0ms startup from last cached snapshots before live refresh completes
    seedSavedCitySummariesFromSnapshots();
    const LocationInfo initialLoc = m_settings->activeLocation();
    if (initialLoc.isValid()) {
        loadCachedSnapshot(initialLoc);
    }

    updateRefreshTimer();
    refreshWeather();
    refreshSavedCitySummaries();
}

void WeatherController::syncModelsFromSettings()
{
    m_savedLocations->setLocations(m_settings->savedLocations(), m_settings->activeLocationIndex());
}

QString WeatherController::resolveRadarSource(const LocationInfo &location) const
{
    // 1. Per-location manual override (if set)
    if (location.isValid()) {
        const QString locOverride = m_settings->radarOverrideForLocation(location.id);
        if (!locOverride.isEmpty() && locOverride != QStringLiteral("auto")) {
            return locOverride;
        }
    }

    // 2. Explicit global override in Settings (if not "auto")
    const QString globalPref = m_settings->radarSource();
    if (!globalPref.isEmpty() && globalPref != QStringLiteral("auto")) {
        return globalPref;
    }

    // 3. Auto mode: pick the best free animated regional radar for the city
    //    (Users can explicitly select OpenWeatherMap in Settings or the radar dropdown if their key has tile access.)
    return RadarTimelineModel::detectBestFreeSource(location);
}

QString WeatherController::activeCityRadarChoice() const
{
    const LocationInfo loc = m_settings->activeLocation();
    if (loc.isValid()) {
        const QString locOverride = m_settings->radarOverrideForLocation(loc.id);
        if (!locOverride.isEmpty()) {
            return locOverride;
        }
    }
    return m_settings->radarSource();
}

QString WeatherController::resolvedRadarSource() const
{
    return resolveRadarSource(m_settings->activeLocation());
}

QString WeatherController::autoDetectedRadarLabel() const
{
    const LocationInfo loc = m_settings->activeLocation();
    const QString autoSrc = RadarTimelineModel::detectBestFreeSource(loc);
    return QStringLiteral("Auto (%1)").arg(RadarTimelineModel::sourceDisplayName(autoSrc));
}

QString WeatherController::fallbackRadarSource() const
{
    const LocationInfo loc = m_settings->activeLocation();
    const QString current = resolvedRadarSource();
    const QString cc = loc.countryCode.trimmed().toUpper();
    const double lat = loc.latitude;
    const double lon = loc.longitude;

    const bool inUs = (cc == QStringLiteral("US") || cc == QStringLiteral("PR"))
        || (cc.isEmpty() && lat >= 24.0 && lat <= 50.0 && lon >= -126.0 && lon <= -66.0);
    const bool inCanada = (cc == QStringLiteral("CA"));
    const bool inEuropeDwd = (lat >= 36.0 && lat <= 68.0 && lon >= -12.0 && lon <= 32.0);
    const bool inEumetsatDisk = (lat >= -35.0 && lat <= 72.0 && lon >= -25.0 && lon <= 55.0);

    if (inUs) {
        if (current != QStringLiteral("nexrad")) {
            return QStringLiteral("nexrad");
        }
        return hasOwmApiKey() ? QStringLiteral("owm") : QStringLiteral("rainviewer");
    }

    if (inCanada) {
        if (current != QStringLiteral("geomet_ca")) {
            return QStringLiteral("geomet_ca");
        }
        return QStringLiteral("nexrad");
    }

    if (inEuropeDwd) {
        if (current != QStringLiteral("eumetsat_rain")) {
            return QStringLiteral("eumetsat_rain");
        }
        return QStringLiteral("dwd_eu");
    }

    if (inEumetsatDisk) {
        if (current != QStringLiteral("eumetsat_rain")) {
            return QStringLiteral("eumetsat_rain");
        }
        return hasOwmApiKey() ? QStringLiteral("owm") : QStringLiteral("rainviewer");
    }

    if (hasOwmApiKey() && current != QStringLiteral("owm")) {
        return QStringLiteral("owm");
    }
    return {};
}

QString WeatherController::fallbackRadarLabel() const
{
    const QString fb = fallbackRadarSource();
    if (fb.isEmpty()) {
        return {};
    }
    return QStringLiteral("Switch to %1").arg(RadarTimelineModel::sourceDisplayName(fb));
}

QVariantList WeatherController::lightningFrames() const
{
    return overlayFramesForLayer(QStringLiteral("lightning"));
}

QVariantList WeatherController::availableMapLayers() const
{
    const LocationInfo loc = m_settings->activeLocation();
    const QString cc = loc.countryCode.trimmed().toUpper();
    const double lat = loc.latitude;
    const double lon = loc.longitude;

    const bool inEumetsatDisk = (lat >= -55.0 && lat <= 72.0 && lon >= -55.0 && lon <= 55.0);
    const bool inEuropePollen = (lat >= 28.0 && lat <= 72.0 && lon >= -15.0 && lon <= 45.0);
    const bool inUs = (cc == QStringLiteral("US") || cc == QStringLiteral("PR"))
        || (cc.isEmpty() && lat >= 24.0 && lat <= 50.0 && lon >= -126.0 && lon <= -66.0);

    auto makeLayer = [](const QString &id,
                        const QString &label,
                        const QString &icon,
                        const QString &kind,
                        bool requiresWeb) {
        return QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("label"), label},
            {QStringLiteral("icon"), icon},
            {QStringLiteral("kind"), kind}, // "radar" | "overlay" | "weatherGrid" | "aqGrid"
            {QStringLiteral("requiresWeb"), requiresWeb},
        };
    };

    QVariantList layers;
    layers.append(makeLayer(QStringLiteral("radar"), QStringLiteral("Radar"), QStringLiteral("weather-showers"), QStringLiteral("radar"), false));
    layers.append(makeLayer(QStringLiteral("satellite"), QStringLiteral("IR Satellite"), QStringLiteral("weather-many-clouds"), QStringLiteral("overlay"), true));

    if (inEumetsatDisk) {
        layers.append(makeLayer(QStringLiteral("lightning"), QStringLiteral("Lightning"), QStringLiteral("weather-storm"), QStringLiteral("overlay"), true));
        layers.append(makeLayer(QStringLiteral("storms"), QStringLiteral("Storm Cells"), QStringLiteral("weather-storm-day"), QStringLiteral("overlay"), true));
    }

    if (inUs) {
        layers.append(makeLayer(QStringLiteral("us_alerts"), QStringLiteral("NWS Alerts"), QStringLiteral("dialog-warning"), QStringLiteral("overlay"), true));
    }

    layers.append(makeLayer(QStringLiteral("wind"), QStringLiteral("Wind"), QStringLiteral("weather-windy"), QStringLiteral("weatherGrid"), true));
    layers.append(makeLayer(QStringLiteral("gusts"), QStringLiteral("Wind Gusts"), QStringLiteral("weather-windy"), QStringLiteral("overlay"), true));
    layers.append(makeLayer(QStringLiteral("temp"), QStringLiteral("Temperature"), QStringLiteral("thermometer"), QStringLiteral("overlay"), true));
    layers.append(makeLayer(QStringLiteral("pressure"), QStringLiteral("Pressure & Isobars"), QStringLiteral("speedometer"), QStringLiteral("overlay"), true));
    layers.append(makeLayer(QStringLiteral("clouds"), QStringLiteral("Clouds"), QStringLiteral("weather-clouds"), QStringLiteral("overlay"), true));
    layers.append(makeLayer(QStringLiteral("precip"), QStringLiteral("24h Rain"), QStringLiteral("raindrop"), QStringLiteral("overlay"), true));
    layers.append(makeLayer(QStringLiteral("snow"), QStringLiteral("Snowfall"), QStringLiteral("weather-snow"), QStringLiteral("overlay"), true));
    layers.append(makeLayer(QStringLiteral("humidity"), QStringLiteral("Humidity"), QStringLiteral("raindrop"), QStringLiteral("overlay"), true));
    layers.append(makeLayer(QStringLiteral("uv"), QStringLiteral("UV Index"), QStringLiteral("weather-clear"), QStringLiteral("overlay"), true));
    layers.append(makeLayer(QStringLiteral("aqi"), QStringLiteral("Air Quality"), QStringLiteral("weather-mist"), QStringLiteral("overlay"), true));
    layers.append(makeLayer(QStringLiteral("dust"), QStringLiteral("Dust Plumes"), QStringLiteral("weather-fog"), QStringLiteral("overlay"), true));

    if (inEuropePollen) {
        layers.append(makeLayer(QStringLiteral("pollen"), QStringLiteral("Pollen"), QStringLiteral("weather-clear"), QStringLiteral("aqGrid"), true));
    }

    if (inEumetsatDisk) {
        layers.append(makeLayer(QStringLiteral("fires"), QStringLiteral("Wildfires"), QStringLiteral("dialog-warning"), QStringLiteral("overlay"), true));
    }

    return layers;
}

QVariantList WeatherController::overlayFramesForLayer(const QString &layerId) const
{
    const LocationInfo loc = m_settings->activeLocation();
    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    QVector<RadarFrame> frames;

    const bool useOwm = m_settings->useOwmMapOverlays() && hasOwmApiKey();
    const QString owmKey = m_secrets->openWeatherMapApiKey();

    if (layerId == QStringLiteral("lightning")) {
        frames = RadarTimelineModel::buildEumetsatLightningFrames(nowUtc);
    } else if (layerId == QStringLiteral("storms")) {
        frames = RadarTimelineModel::buildEumetsatStormCellsFrames(nowUtc);
    } else if (layerId == QStringLiteral("fires")) {
        frames = RadarTimelineModel::buildEumetsatWildfiresFrames(nowUtc);
    } else if (layerId == QStringLiteral("us_alerts")) {
        frames = RadarTimelineModel::buildNoaaUsWarningsFrames(nowUtc);
    } else if (layerId == QStringLiteral("aqi")) {
        frames = RadarTimelineModel::buildWaqiAirQualityFrames(nowUtc);
    } else if (layerId == QStringLiteral("dust")) {
        const bool inEumetsatDisk = (loc.latitude >= -55.0 && loc.latitude <= 72.0
                                     && loc.longitude >= -55.0 && loc.longitude <= 55.0);
        frames = inEumetsatDisk
            ? RadarTimelineModel::buildEumetsatDustRgbFrames(nowUtc)
            : RadarTimelineModel::buildNasaAodDustFrames(nowUtc);
    } else if (layerId == QStringLiteral("snow")) {
        frames = RadarTimelineModel::buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_Snow-Accum1h"), nowUtc);
    } else if (layerId == QStringLiteral("precip")) {
        frames = useOwm
            ? RadarTimelineModel::buildOwmLayerFrames(QStringLiteral("precipitation_new"), owmKey, nowUtc)
            : RadarTimelineModel::buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_PrecipRate"), nowUtc);
    } else if (layerId == QStringLiteral("pressure")) {
        frames = useOwm
            ? RadarTimelineModel::buildOwmLayerFrames(QStringLiteral("pressure_new"), owmKey, nowUtc)
            : RadarTimelineModel::buildGeoMetGdpsFrames(
                  QStringLiteral("GDPS_15km_Pressure_MSL"),
                  nowUtc,
                  {QStringLiteral("GDPS_15km_Pressure_MSL-Contour"), QStringLiteral("GDPS_15km_HighLowPressure_MSL")});
    } else if (layerId == QStringLiteral("humidity")) {
        frames = RadarTimelineModel::buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_RelativeHumidity_2m"), nowUtc);
    } else if (layerId == QStringLiteral("temp")) {
        frames = useOwm
            ? RadarTimelineModel::buildOwmLayerFrames(QStringLiteral("temp_new"), owmKey, nowUtc)
            : RadarTimelineModel::buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_AirTemp_2m"), nowUtc);
    } else if (layerId == QStringLiteral("clouds")) {
        frames = useOwm
            ? RadarTimelineModel::buildOwmLayerFrames(QStringLiteral("clouds_new"), owmKey, nowUtc)
            : RadarTimelineModel::buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_TotalCloudCover"), nowUtc);
    } else if (layerId == QStringLiteral("gusts")) {
        frames = RadarTimelineModel::buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_WindGust_10m"), nowUtc);
    } else if (layerId == QStringLiteral("uv")) {
        frames = RadarTimelineModel::buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_UVIndex"), nowUtc);
    } else if (layerId == QStringLiteral("satellite")) {
        const double lon = loc.longitude;
        if (lon >= -55.0 && lon <= 55.0) {
            frames = RadarTimelineModel::buildEumetsatIrSatelliteFrames(nowUtc);
        } else if (lon > 55.0) {
            frames = RadarTimelineModel::buildHimawariSatelliteFrames(nowUtc);
        } else if (lon >= -110.0) {
            frames = RadarTimelineModel::buildGoesSatelliteFrames(nowUtc, false);
        } else {
            frames = RadarTimelineModel::buildGoesSatelliteFrames(nowUtc, true);
        }
    }

    QVariantList out;
    out.reserve(frames.size());
    for (const RadarFrame &f : frames) {
        out.append(QVariantMap{
            {QStringLiteral("timestamp"), f.timestampUtc.toSecsSinceEpoch()},
            {QStringLiteral("label"), f.label},
            {QStringLiteral("tileUrlTemplate"), f.tileUrlTemplate},
            {QStringLiteral("extraTileUrlTemplates"), f.extraTileUrlTemplates},
            {QStringLiteral("maxNativeZoom"), f.maxNativeZoom},
        });
    }
    return out;
}

QString WeatherController::overlayAttributionForLayer(const QString &layerId) const
{
    const LocationInfo loc = m_settings->activeLocation();
    const bool useOwm = m_settings->useOwmMapOverlays() && hasOwmApiKey();
    if (useOwm
        && (layerId == QStringLiteral("precip") || layerId == QStringLiteral("pressure")
            || layerId == QStringLiteral("temp") || layerId == QStringLiteral("clouds"))) {
        return QStringLiteral("Map Overlay: OpenWeatherMap (Live)");
    }
    if (layerId == QStringLiteral("snow") || layerId == QStringLiteral("precip")
        || layerId == QStringLiteral("pressure") || layerId == QStringLiteral("humidity")
        || layerId == QStringLiteral("temp") || layerId == QStringLiteral("clouds")
        || layerId == QStringLiteral("gusts") || layerId == QStringLiteral("uv")) {
        return QStringLiteral("Forecast Model: MSC GeoMet GDPS 15km (Global, 1h)");
    }
    if (layerId == QStringLiteral("lightning")) {
        return QStringLiteral("Lightning: EUMETSAT MTG LI (Europe/Africa, 5m)");
    }
    if (layerId == QStringLiteral("storms")) {
        return QStringLiteral("Storm Cells: EUMETSAT RDT (Europe/Africa, 15m)");
    }
    if (layerId == QStringLiteral("fires")) {
        return QStringLiteral("Wildfires: EUMETSAT MTG FRP (Europe/Africa, 10m)");
    }
    if (layerId == QStringLiteral("us_alerts")) {
        return QStringLiteral("Weather Alerts: NOAA / National Weather Service (US)");
    }
    if (layerId == QStringLiteral("aqi")) {
        return QStringLiteral("Air Quality Stations: World Air Quality Index (WAQI / AQICN)");
    }
    if (layerId == QStringLiteral("dust")) {
        const bool inEumetsatDisk = (loc.latitude >= -55.0 && loc.latitude <= 72.0
                                     && loc.longitude >= -55.0 && loc.longitude <= 55.0);
        return inEumetsatDisk
            ? QStringLiteral("Dust RGB Satellite: EUMETSAT Meteosat MTG (Magenta = Dust, Red-Brown = High Cloud, Green = Cirrus)")
            : QStringLiteral("Dust & Aerosol Optical Depth: NASA GIBS MODIS (Global)");
    }
    if (layerId == QStringLiteral("satellite")) {
        const double lon = loc.longitude;
        if (lon >= -55.0 && lon <= 55.0) {
            return QStringLiteral("IR Satellite: EUMETSAT Meteosat MTG (Europe/Africa)");
        }
        if (lon > 55.0) {
            return QStringLiteral("IR Satellite: JMA Himawari-9 / NASA GIBS (Asia/Oceania)");
        }
        if (lon >= -110.0) {
            return QStringLiteral("IR Satellite: NOAA GOES-East / NASA GIBS (Americas)");
        }
        return QStringLiteral("IR Satellite: NOAA GOES-West / NASA GIBS (Pacific/W. Americas)");
    }
    return {};
}

void WeatherController::syncRadarSourceForActiveCity()
{
    const QString resolved = resolvedRadarSource();
    m_radarModel->setActiveSource(resolved);
    Q_EMIT radarSelectionChanged();
}

void WeatherController::setRadarSourceForActiveCity(const QString &source)
{
    const LocationInfo loc = m_settings->activeLocation();
    if (loc.isValid()) {
        if (source == QStringLiteral("auto")) {
            m_settings->setRadarOverrideForLocation(loc.id, QStringLiteral("auto"));
            if (m_settings->radarSource() != QStringLiteral("auto")) {
                m_settings->setRadarSource(QStringLiteral("auto"));
            }
        } else {
            m_settings->setRadarOverrideForLocation(loc.id, source);
        }
    } else {
        m_settings->setRadarSource(source);
    }
    syncRadarSourceForActiveCity();
}

void WeatherController::updateRefreshTimer()
{
    const int ms = m_settings->refreshIntervalMinutes() * 60 * 1000;
    m_refreshTimer.setInterval(ms);
    if (!m_refreshTimer.isActive()) {
        m_refreshTimer.start();
    }
}

void WeatherController::refreshAll()
{
    refreshWeather();
    refreshSavedCitySummaries();
    if (m_radarModel) {
        m_radarModel->refresh();
    }
    Q_EMIT periodicRefreshTriggered();
}

void WeatherController::refreshWeather()
{
    const LocationInfo loc = m_settings->activeLocation();
    if (!loc.isValid()) {
        return;
    }
    m_lastFetchedLocation = loc;

    m_loading = true;
    Q_EMIT loadingChanged();

    const QString locId = loc.id;
    auto handleResult = [this, loc, locId](const WeatherBundle &bundle, const QString &err) {
        m_loading = false;
        Q_EMIT loadingChanged();

        if (m_settings->activeLocation().id != locId) {
            return;
        }

        if (!err.isEmpty()) {
            if (m_current.valid && m_showingCachedData) {
                m_errorString = QStringLiteral("Offline — showing cached forecast from %1 (%2)")
                                    .arg(lastUpdatedLabel(), err);
            } else {
                m_errorString = err;
            }
            Q_EMIT errorChanged();
            return;
        }

        if (!m_errorString.isEmpty()) {
            m_errorString.clear();
            Q_EMIT errorChanged();
        }

        m_current = bundle.current;
        m_lastBundle = bundle;
        m_showingCachedData = false;
        m_hourlyModel->setItems(bundle.hourly);
        m_dailyModel->setItems(bundle.daily);
        Q_EMIT weatherChanged();

        saveCachedSnapshot(loc, bundle, m_currentUsAqi, m_currentPm25);

        CityWeatherSummary sum;
        sum.valid = bundle.current.valid;
        sum.temperatureC = bundle.current.temperatureC;
        sum.wmoCode = bundle.current.wmoCode;
        sum.isDay = bundle.current.isDay;
        sum.conditionText = bundle.current.conditionText;
        sum.iconName = bundle.current.iconName;
        sum.windSpeedKmh = bundle.current.windSpeedKmh;
        sum.humidity = bundle.current.humidity;
        sum.timezone = bundle.timezone.isEmpty() ? loc.timezone : bundle.timezone;
        m_savedLocations->setSummary(loc.id, sum);
        Q_EMIT savedCityPinsChanged();
    };

    if (m_settings->weatherProvider() == QStringLiteral("openweathermap")) {
        m_owm->fetchWeather(loc, m_secrets->openWeatherMapApiKey(), handleResult);
    } else {
        m_openMeteo->fetchWeather(loc, m_secrets->openMeteoApiKey(), handleResult);
    }

    fetchCurrentAqi(loc);
    fetchMinutely15Nowcast(loc);
    fetchActiveAlerts(loc);
}

QVariantList WeatherController::savedCityPins() const
{
    return m_savedLocations->mapPins();
}

QString WeatherController::snapshotDirectoryPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
        + QStringLiteral("/plasmacast/snapshots");
}

QString WeatherController::snapshotFilePathForId(const QString &locationId)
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
    return snapshotDirectoryPath() + QLatin1Char('/') + safe + QStringLiteral(".json");
}

bool WeatherController::loadCachedSnapshot(const LocationInfo &location)
{
    if (!location.isValid() || location.id.isEmpty()) {
        return false;
    }
    QFile f(snapshotFilePathForId(location.id));
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        return false;
    }
    const QJsonObject root = doc.object();
    const WeatherBundle bundle = WeatherBundle::fromJson(root.value(QStringLiteral("bundle")).toObject());
    if (!bundle.current.valid) {
        return false;
    }

    m_current = bundle.current;
    m_lastBundle = bundle;
    m_showingCachedData = true;
    m_hourlyModel->setItems(bundle.hourly);
    m_dailyModel->setItems(bundle.daily);

    if (root.contains(QStringLiteral("usAqi"))) {
        const int cachedAqi = root.value(QStringLiteral("usAqi")).toInt(-1);
        if (cachedAqi >= 0) {
            m_currentUsAqi = cachedAqi;
            m_currentPm25 = root.value(QStringLiteral("pm25")).toDouble(0.0);
            Q_EMIT aqiChanged();
        }
    }

    // Restore non-expired cached alerts immediately (0ms startup even when Meteoalarm/NWS takes 5-10s)
    if (root.contains(QStringLiteral("alerts"))) {
        const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
        QVariantList validCachedAlerts;
        const QJsonArray alertArr = root.value(QStringLiteral("alerts")).toArray();
        for (const QJsonValue &av : alertArr) {
            const QVariantMap item = av.toObject().toVariantMap();
            const qint64 expSecs = item.value(QStringLiteral("expiresEpoch")).toLongLong();
            if (expSecs > 0 && expSecs < nowSecs) {
                continue;
            }
            if (!item.value(QStringLiteral("event")).toString().isEmpty()) {
                validCachedAlerts.append(item);
            }
        }
        if (m_activeAlerts != validCachedAlerts) {
            m_activeAlerts = validCachedAlerts;
            Q_EMIT alertsChanged();
        }
    }

    Q_EMIT weatherChanged();
    return true;
}

void WeatherController::saveCachedSnapshot(const LocationInfo &location,
                                           const WeatherBundle &bundle,
                                           int usAqi,
                                           double pm25)
{
    if (!location.isValid() || location.id.isEmpty() || !bundle.current.valid) {
        return;
    }
    QDir().mkpath(snapshotDirectoryPath());
    QSaveFile f(snapshotFilePathForId(location.id));
    if (!f.open(QIODevice::WriteOnly)) {
        return;
    }
    QJsonObject root{
        {QStringLiteral("version"), 1},
        {QStringLiteral("locationId"), location.id},
        {QStringLiteral("bundle"), bundle.toJson()},
        {QStringLiteral("usAqi"), usAqi},
        {QStringLiteral("pm25"), pm25},
        {QStringLiteral("alerts"), QJsonArray::fromVariantList(m_activeAlerts)},
    };
    f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    f.commit();
}

void WeatherController::persistActiveAlertsToSnapshot()
{
    const LocationInfo loc = m_settings->activeLocation();
    if (loc.isValid() && m_lastBundle.current.valid) {
        saveCachedSnapshot(loc, m_lastBundle, m_currentUsAqi, m_currentPm25);
    }
}

void WeatherController::seedSavedCitySummariesFromSnapshots()
{
    const QVector<LocationInfo> locs = m_settings->savedLocations();
    QHash<QString, CityWeatherSummary> seeded;
    for (const LocationInfo &loc : locs) {
        if (loc.id.isEmpty()) {
            continue;
        }
        QFile f(snapshotFilePathForId(loc.id));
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
    if (!seeded.isEmpty()) {
        m_savedLocations->setSummaries(seeded);
        Q_EMIT savedCityPinsChanged();
    }
}

QHash<QString, CityWeatherSummary> WeatherController::parseBatchedSummariesJson(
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

void WeatherController::refreshSavedCitySummaries()
{
    const QVector<LocationInfo> locs = m_settings->savedLocations();
    if (locs.isEmpty()) {
        return;
    }

    QStringList lats;
    QStringList lons;
    lats.reserve(locs.size());
    lons.reserve(locs.size());
    for (const LocationInfo &loc : locs) {
        lats.append(QString::number(loc.latitude, 'f', 4));
        lons.append(QString::number(loc.longitude, 'f', 4));
    }

    QUrl url(QStringLiteral("https://api.open-meteo.com/v1/forecast"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("latitude"), lats.join(QLatin1Char(',')));
    q.addQueryItem(QStringLiteral("longitude"), lons.join(QLatin1Char(',')));
    q.addQueryItem(QStringLiteral("current"),
                   QStringLiteral("temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m,is_day"));
    q.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, locs]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            return;
        }
        const auto summaries = parseBatchedSummariesJson(reply->readAll(), locs);
        if (!summaries.isEmpty()) {
            m_savedLocations->setSummaries(summaries);
            Q_EMIT savedCityPinsChanged();
        }
    });
}

void WeatherController::addLocation(const LocationInfo &location, bool makeActive)
{
    m_settings->addLocation(location, makeActive);
}

void WeatherController::addSearchResult(int searchIndex)
{
    const LocationInfo loc = m_geocoding->locationAt(searchIndex);
    if (loc.isValid()) {
        m_settings->addLocation(loc, true);
        m_geocoding->clear();
    }
}

void WeatherController::removeLocation(int index)
{
    m_settings->removeLocation(index);
}

void WeatherController::moveLocation(int fromIndex, int toIndex)
{
    m_settings->moveLocation(fromIndex, toIndex);
}

void WeatherController::selectLocation(int index)
{
    m_settings->setActiveLocationIndex(index);
}

void WeatherController::cycleLocation(int delta)
{
    const int total = static_cast<int>(m_settings->savedLocations().size());
    if (total <= 1 || delta == 0) {
        return;
    }
    const int cur = m_settings->activeLocationIndex();
    const int next = ((cur + (delta > 0 ? 1 : -1)) % total + total) % total;
    m_settings->setActiveLocationIndex(next);
}

QString WeatherController::moonPhaseLabel() const
{
    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    return QStringLiteral("%1 %2 (%3%)")
        .arg(WeatherUtils::moonPhaseGlyph(nowUtc),
             WeatherUtils::moonPhaseName(nowUtc),
             QString::number(WeatherUtils::moonIlluminationPercent(nowUtc)));
}

QVariantMap WeatherController::astronomyDetails() const
{
    const auto &days = m_dailyModel->items();
    const auto &hours = m_hourlyModel->items();
    const LocationInfo loc = m_settings->activeLocation();

    QDateTime sunrise, sunset, tomSunrise, tomSunset;
    if (!days.isEmpty()) {
        sunrise = days.at(0).sunrise;
        sunset = days.at(0).sunset;
    }
    if (days.size() > 1) {
        tomSunrise = days.at(1).sunrise;
        tomSunset = days.at(1).sunset;
    }

    int nightCloudSum = 0;
    int nightCount = 0;
    int nightMaxPrecip = 0;
    const QDateTime startTs = !hours.isEmpty() ? hours.first().timestamp : QDateTime();
    for (int i = 0; i < hours.size(); ++i) {
        if (startTs.isValid() && hours.at(i).timestamp.isValid()) {
            if (startTs.secsTo(hours.at(i).timestamp) > 24 * 3600) {
                break;
            }
        } else if (i >= 24) {
            break;
        }
        if (!hours.at(i).isDay) {
            nightCloudSum += hours.at(i).cloudCover;
            nightMaxPrecip = std::max(nightMaxPrecip, hours.at(i).precipitationProb);
            ++nightCount;
        }
    }
    const int avgNightCloud = (nightCount > 0) ? qRound(static_cast<double>(nightCloudSum) / nightCount)
                                               : m_current.cloudCover;

    return WeatherUtils::computeAstronomyDetails(
        loc.latitude,
        sunrise,
        sunset,
        tomSunrise,
        tomSunset,
        avgNightCloud,
        nightMaxPrecip,
        m_current.visibilityKm,
        QDateTime::currentDateTimeUtc(),
        m_settings->use12HourClock());
}

QString WeatherController::nextPrecipSummary() const
{
    if (!m_minutely15Summary.isEmpty()) {
        return m_minutely15Summary;
    }
    const auto &items = m_hourlyModel->items();
    const bool use12h = m_settings->use12HourClock();
    const QDateTime startTs = !items.isEmpty() ? items.first().timestamp : QDateTime();
    for (int i = 0; i < items.size(); ++i) {
        const HourlyForecast &h = items.at(i);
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

QString WeatherController::pressureTrendLabel() const
{
    const auto &items = m_hourlyModel->items();
    if (!m_current.valid || items.size() < 2) {
        return QStringLiteral("Cloud cover %1%").arg(m_current.cloudCover);
    }
    // Support both 1-hourly (Open-Meteo) and 3-hourly (OpenWeatherMap) forecast steps
    const qint64 stepSecs = items.at(0).timestamp.secsTo(items.at(1).timestamp);
    double deltaHpa = 0.0;
    if (stepSecs >= 7200) {
        deltaHpa = items.at(1).pressureHpa - m_current.pressureHpa;
    } else if (items.size() >= 4) {
        deltaHpa = items.at(3).pressureHpa - items.at(0).pressureHpa;
    } else {
        deltaHpa = items.last().pressureHpa - items.first().pressureHpa;
    }
    QString arrow = QStringLiteral("→ Steady");
    if (deltaHpa >= 1.2) {
        arrow = QStringLiteral("↑ Rising");
    } else if (deltaHpa <= -1.2) {
        arrow = QStringLiteral("↓ Falling");
    }
    if (std::abs(deltaHpa) < 0.6) {
        return QStringLiteral("%1 • Clouds %2%").arg(arrow).arg(m_current.cloudCover);
    }
    const QString sign = deltaHpa > 0.0 ? QStringLiteral("+") : QString();
    if (m_settings->isImperial()) {
        return QStringLiteral("%1 (%2%3 inHg/3h)")
            .arg(arrow, sign, QString::number(WeatherUtils::hpaToInHg(deltaHpa), 'f', 2));
    }
    return QStringLiteral("%1 (%2%3 hPa/3h)")
        .arg(arrow, sign, QString::number(deltaHpa, 'f', 1));
}

QString WeatherController::dewPointComfortLabel() const
{
    return QStringLiteral("Dew pt %1 • %2")
        .arg(formatTemp(m_current.dewPointC), WeatherUtils::dewPointComfort(m_current.dewPointC));
}

void WeatherController::fetchMinutely15Nowcast(const LocationInfo &location)
{
    QUrl url(QStringLiteral("https://api.open-meteo.com/v1/forecast"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("latitude"), QString::number(location.latitude, 'f', 4));
    q.addQueryItem(QStringLiteral("longitude"), QString::number(location.longitude, 'f', 4));
    q.addQueryItem(QStringLiteral("minutely_15"), QStringLiteral("precipitation,snowfall,weather_code"));
    q.addQueryItem(QStringLiteral("forecast_minutely_15"), QStringLiteral("12"));
    q.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
    QNetworkReply *reply = m_nam->get(req);
    const QString locId = location.id;
    connect(reply, &QNetworkReply::finished, this, [this, reply, locId]() {
        reply->deleteLater();
        if (m_settings->activeLocation().id != locId || reply->error() != QNetworkReply::NoError) {
            return;
        }
        const QJsonObject root = QJsonDocument::fromJson(reply->readAll()).object();
        const QJsonObject m15 = root.value(QStringLiteral("minutely_15")).toObject();
        const QJsonArray times = m15.value(QStringLiteral("time")).toArray();
        const QJsonArray precs = m15.value(QStringLiteral("precipitation")).toArray();
        const QJsonArray snows = m15.value(QStringLiteral("snowfall")).toArray();
        const QJsonArray wmos = m15.value(QStringLiteral("weather_code")).toArray();

        const bool use12h = m_settings->use12HourClock();
        QVariantList list;
        int firstWetIdx = -1;
        int lastWetIdx = -1;
        bool anySnow = false;
        const int n = std::min<int>(static_cast<int>(times.size()), 12);
        list.reserve(n);
        for (int i = 0; i < n; ++i) {
            const QDateTime dt = QDateTime::fromString(times.at(i).toString(), Qt::ISODate);
            const double p = (i < precs.size()) ? precs.at(i).toDouble(0.0) : 0.0;
            const double s = (i < snows.size()) ? snows.at(i).toDouble(0.0) : 0.0;
            const int wmo = (i < wmos.size()) ? wmos.at(i).toInt(0) : 0;
            const bool isSnow = (s > 0.01) || (WeatherUtils::precipType(wmo, m_current.temperatureC) == QStringLiteral("snow"));
            const bool wet = (p >= 0.05 || s >= 0.03);
            if (wet) {
                if (firstWetIdx < 0) firstWetIdx = i;
                lastWetIdx = i;
                if (isSnow) anySnow = true;
            }
            list.append(QVariantMap{
                {QStringLiteral("timeLabel"), i == 0 ? QStringLiteral("Now") : WeatherUtils::formatClock(dt, use12h, true)},
                {QStringLiteral("precipMm"), p},
                {QStringLiteral("snowfallCm"), s},
                {QStringLiteral("isSnow"), isSnow},
                {QStringLiteral("precipType"), isSnow ? QStringLiteral("snow") : WeatherUtils::precipType(wmo, m_current.temperatureC)},
            });
        }

        m_minutely15Precip = list;
        m_hasMinutely15Precip = (firstWetIdx >= 0);
        if (firstWetIdx >= 0) {
            const QString kind = anySnow ? QStringLiteral("Snow") : QStringLiteral("Rain");
            if (firstWetIdx == 0) {
                if (lastWetIdx < n - 1 && lastWetIdx + 1 < times.size()) {
                    const QDateTime clearDt = QDateTime::fromString(times.at(lastWetIdx + 1).toString(), Qt::ISODate);
                    m_minutely15Summary = QStringLiteral("%1 now — easing around %2")
                        .arg(kind, WeatherUtils::formatClock(clearDt, use12h, true));
                } else {
                    m_minutely15Summary = QStringLiteral("%1 continuing for the next 2+ hours").arg(kind);
                }
            } else {
                const int mins = firstWetIdx * 15;
                const QDateTime startDt = QDateTime::fromString(times.at(firstWetIdx).toString(), Qt::ISODate);
                m_minutely15Summary = QStringLiteral("%1 starting in ~%2 min (%3)")
                    .arg(kind)
                    .arg(mins)
                    .arg(WeatherUtils::formatClock(startDt, use12h, true));
            }
        } else {
            m_minutely15Summary.clear();
        }
        Q_EMIT minutely15Changed();
        Q_EMIT weatherChanged();
    });
}

QString WeatherController::currentAqiCategory() const
{
    return WeatherUtils::aqiCategory(m_currentUsAqi);
}

void WeatherController::fetchCurrentAqi(const LocationInfo &location)
{
    QUrl url(QStringLiteral("https://air-quality-api.open-meteo.com/v1/air-quality"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("latitude"), QString::number(location.latitude, 'f', 4));
    q.addQueryItem(QStringLiteral("longitude"), QString::number(location.longitude, 'f', 4));
    q.addQueryItem(QStringLiteral("current"),
                   QStringLiteral("us_aqi,european_aqi,pm2_5,pm10,ozone,nitrogen_dioxide,sulphur_dioxide,"
                                  "alder_pollen,birch_pollen,grass_pollen,mugwort_pollen,olive_pollen,ragweed_pollen"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
    QNetworkReply *reply = m_nam->get(req);
    const QString locId = location.id;
    connect(reply, &QNetworkReply::finished, this, [this, reply, locId]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            return;
        }
        if (m_settings->activeLocation().id != locId) {
            return;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
        const QJsonObject cur = doc.object().value(QStringLiteral("current")).toObject();
        if (cur.contains(QStringLiteral("us_aqi")) && !cur.value(QStringLiteral("us_aqi")).isNull()) {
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
            if (m_lastBundle.current.valid) {
                saveCachedSnapshot(m_settings->activeLocation(), m_lastBundle, m_currentUsAqi, m_currentPm25);
            }
        }
    });
}

QVariantMap WeatherController::parseModelComparisonJson(const QByteArray &jsonData, bool imperial, bool use12h)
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

void WeatherController::fetchModelComparison()
{
    const LocationInfo loc = m_settings->activeLocation();
    if (!loc.isValid() || m_modelComparisonLoading) {
        return;
    }

    m_modelComparisonLoading = true;
    m_modelComparisonLocId = loc.id;
    Q_EMIT modelComparisonChanged();

    QUrl url(QStringLiteral("https://api.open-meteo.com/v1/forecast"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("latitude"), QString::number(loc.latitude, 'f', 4));
    q.addQueryItem(QStringLiteral("longitude"), QString::number(loc.longitude, 'f', 4));
    q.addQueryItem(QStringLiteral("hourly"), QStringLiteral("temperature_2m,precipitation"));
    q.addQueryItem(QStringLiteral("forecast_days"), QStringLiteral("3"));
    q.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
    q.addQueryItem(QStringLiteral("models"),
                   QStringLiteral("ecmwf_ifs025,gfs_seamless,icon_seamless,meteofrance_seamless,gem_seamless"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
    QNetworkReply *reply = m_nam->get(req);
    const QString locId = loc.id;
    connect(reply, &QNetworkReply::finished, this, [this, reply, locId]() {
        reply->deleteLater();
        m_modelComparisonLoading = false;
        if (m_settings->activeLocation().id != locId) {
            Q_EMIT modelComparisonChanged();
            return;
        }
        if (reply->error() == QNetworkReply::NoError) {
            m_modelComparisonData = parseModelComparisonJson(
                reply->readAll(), m_settings->isImperial(), m_settings->use12HourClock());
        }
        Q_EMIT modelComparisonChanged();
    });
}

QVariantList WeatherController::parseEcccAlertsJson(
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

void WeatherController::sendDesktopNotification(const QString &title, const QString &body, bool urgent)
{
    if (!m_settings->notificationsEnabled()) {
        return;
    }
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

void WeatherController::fetchActiveAlerts(const LocationInfo &location)
{
    const QString cc = location.countryCode.trimmed().toUpper();
    const QString locId = location.id;

    // 1. Official NOAA NWS Active Alerts API for US / Puerto Rico
    if (cc == QStringLiteral("US") || cc == QStringLiteral("PR")) {
        const QUrl url(QStringLiteral("https://api.weather.gov/alerts/active?point=%1,%2")
                           .arg(location.latitude, 0, 'f', 4)
                           .arg(location.longitude, 0, 'f', 4));
        QNetworkRequest req(url);
        req.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("PlasmaCast/1.0 (https://github.com/colonelpanik/plasmacast)"));
        req.setRawHeader("Accept", "application/geo+json");
        QNetworkReply *reply = m_nam->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, locId, locName = location.name]() {
            reply->deleteLater();
            if (m_settings->activeLocation().id != locId) {
                return;
            }
            if (reply->error() != QNetworkReply::NoError) {
                // Keep existing still-valid alerts on transient network errors
                return;
            }
            QVariantList alerts;
            const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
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
                if ((severity == QStringLiteral("Extreme") || severity == QStringLiteral("Severe"))
                    && !id.isEmpty() && !m_notifiedAlertIds.contains(id)) {
                    m_notifiedAlertIds.insert(id);
                    sendDesktopNotification(
                        QStringLiteral("%1 — %2").arg(locName, event),
                        headline,
                        severity == QStringLiteral("Extreme"));
                }
                if (alerts.size() >= 6) {
                    break;
                }
            }
            m_activeAlerts = alerts;
            Q_EMIT alertsChanged();
            persistActiveAlertsToSnapshot();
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
        QNetworkRequest req(url);
        req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
        QNetworkReply *reply = m_nam->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, locId, locName = location.name]() {
            reply->deleteLater();
            if (m_settings->activeLocation().id != locId) {
                return;
            }
            if (reply->error() != QNetworkReply::NoError) {
                // Keep existing still-valid alerts on transient network errors
                return;
            }
            const QVariantList alerts = parseEcccAlertsJson(
                reply->readAll(), locName, m_settings->use12HourClock());
            for (const QVariant &v : alerts) {
                const QVariantMap item = v.toMap();
                const QString sev = item.value(QStringLiteral("severity")).toString();
                const QString id = item.value(QStringLiteral("id")).toString();
                if ((sev == QStringLiteral("Extreme") || sev == QStringLiteral("Severe"))
                    && !id.isEmpty() && !m_notifiedAlertIds.contains(id)) {
                    m_notifiedAlertIds.insert(id);
                    sendDesktopNotification(
                        QStringLiteral("%1 — %2").arg(locName, item.value(QStringLiteral("event")).toString()),
                        item.value(QStringLiteral("headline")).toString(),
                        sev == QStringLiteral("Extreme"));
                }
            }
            m_activeAlerts = alerts;
            Q_EMIT alertsChanged();
            persistActiveAlertsToSnapshot();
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
        if (!m_activeAlerts.isEmpty()) {
            m_activeAlerts.clear();
            Q_EMIT alertsChanged();
        }
        return;
    }

    const QUrl url(QStringLiteral("https://feeds.meteoalarm.org/feeds/meteoalarm-legacy-atom-%1").arg(slug));
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply *reply = m_nam->get(req);
    const QString cityLower = location.name.toLower();
    const QString regionLower = location.region.toLower();
    connect(reply, &QNetworkReply::finished, this, [this, reply, locId, locName = location.name, cityLower, regionLower]() {
        reply->deleteLater();
        if (m_settings->activeLocation().id != locId) {
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            // Keep existing still-valid alerts on transient network errors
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
                    if (isHighSev && !id.isEmpty() && !m_notifiedAlertIds.contains(id)) {
                        m_notifiedAlertIds.insert(id);
                        sendDesktopNotification(
                            QStringLiteral("%1 — %2").arg(locName, effEvent),
                            area.isEmpty() ? title : QStringLiteral("%1 (%2)").arg(title, area),
                            severity == QStringLiteral("Extreme"));
                    }
                } else if (isHighSev && nationalSevere.size() < 3) {
                    nationalSevere.append(item);
                }
            }
        }

        // Preserve any already-enriched CAP descriptions for matching alert IDs so auto-refresh
        // never briefly clears the warning text while CAP XML re-fetches.
        QHash<QString, QVariantMap> prevById;
        for (const QVariant &v : std::as_const(m_activeAlerts)) {
            const QVariantMap pm = v.toMap();
            const QString pid = pm.value(QStringLiteral("id")).toString();
            if (!pid.isEmpty()) {
                prevById.insert(pid, pm);
            }
        }

        // Prefer alerts matching the active city/region; otherwise don't spam unrelated regions
        // unless there's an active Severe/Extreme national warning.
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
        persistActiveAlertsToSnapshot();

        for (const QString &capUrl : std::as_const(capUrlsToFetch)) {
            enrichMeteoalarmCapDetails(locId, capUrl);
        }
    });
}

void WeatherController::enrichMeteoalarmCapDetails(const QString &locId, const QString &capUrl)
{
    if (capUrl.isEmpty()) {
        return;
    }
    QNetworkRequest req{QUrl(capUrl)};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, locId, capUrl]() {
        reply->deleteLater();
        if (m_settings->activeLocation().id != locId || reply->error() != QNetworkReply::NoError) {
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
            persistActiveAlertsToSnapshot();
        }
    });
}

void WeatherController::detectCurrentLocation()
{
    if (m_detectingLocation) {
        return;
    }
    m_detectingLocation = true;
    m_detectLocationError.clear();
    Q_EMIT detectingLocationChanged();

    QNetworkRequest req(QUrl(QStringLiteral("https://get.geojs.io/v1/ip/geo.json")));
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        m_detectingLocation = false;

        if (reply->error() != QNetworkReply::NoError) {
            m_detectLocationError = QStringLiteral("Could not detect location: %1").arg(reply->errorString());
            Q_EMIT detectingLocationChanged();
            return;
        }

        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        const QString city = obj.value(QStringLiteral("city")).toString().trimmed();
        const double lat = obj.value(QStringLiteral("latitude")).toString().toDouble();
        const double lon = obj.value(QStringLiteral("longitude")).toString().toDouble();
        if (city.isEmpty() || (qFuzzyIsNull(lat) && qFuzzyIsNull(lon))) {
            m_detectLocationError = QStringLiteral("Location service returned no city coordinates.");
            Q_EMIT detectingLocationChanged();
            return;
        }

        LocationInfo loc;
        loc.id = QStringLiteral("geoip_%1_%2").arg(lat, 0, 'f', 3).arg(lon, 0, 'f', 3);
        loc.name = city;
        loc.region = obj.value(QStringLiteral("region")).toString().trimmed();
        loc.country = obj.value(QStringLiteral("country")).toString().trimmed();
        loc.countryCode = obj.value(QStringLiteral("country_code")).toString().trimmed().toUpper();
        loc.latitude = lat;
        loc.longitude = lon;
        loc.timezone = obj.value(QStringLiteral("timezone")).toString(QStringLiteral("auto"));

        m_detectLocationError.clear();
        Q_EMIT detectingLocationChanged();
        addLocation(loc, true);
    });
}

void WeatherController::inspectMapPoint(double lat, double lon)
{
    const int gen = ++m_inspectGeneration;
    const QString coordLabel = QStringLiteral("%1°%2, %3°%4")
                                   .arg(std::abs(lat), 0, 'f', 2)
                                   .arg(lat >= 0 ? QStringLiteral("N") : QStringLiteral("S"))
                                   .arg(std::abs(lon), 0, 'f', 2)
                                   .arg(lon >= 0 ? QStringLiteral("E") : QStringLiteral("W"));

    m_inspectedPoint = QVariantMap{
        {QStringLiteral("loading"), true},
        {QStringLiteral("valid"), false},
        {QStringLiteral("latitude"), lat},
        {QStringLiteral("longitude"), lon},
        {QStringLiteral("coordLabel"), coordLabel},
        {QStringLiteral("placeName"), coordLabel},
        {QStringLiteral("region"), QString()},
        {QStringLiteral("country"), QString()},
        {QStringLiteral("countryCode"), QString()},
        {QStringLiteral("error"), QString()},
    };
    Q_EMIT inspectedPointChanged();

    // 1. Fetch instant point weather from Open-Meteo
    QUrl wUrl(QStringLiteral("https://api.open-meteo.com/v1/forecast"));
    QUrlQuery wq;
    wq.addQueryItem(QStringLiteral("latitude"), QString::number(lat, 'f', 4));
    wq.addQueryItem(QStringLiteral("longitude"), QString::number(lon, 'f', 4));
    wq.addQueryItem(QStringLiteral("current"),
                    QStringLiteral("temperature_2m,relative_humidity_2m,precipitation,weather_code,"
                                   "pressure_msl,wind_speed_10m,wind_direction_10m,is_day"));
    wq.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
    wUrl.setQuery(wq);

    QNetworkRequest wReq(wUrl);
    wReq.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
    QNetworkReply *wReply = m_nam->get(wReq);
    connect(wReply, &QNetworkReply::finished, this, [this, wReply, gen]() {
        wReply->deleteLater();
        if (gen != m_inspectGeneration) {
            return;
        }
        m_inspectedPoint.insert(QStringLiteral("loading"), false);
        if (wReply->error() != QNetworkReply::NoError) {
            m_inspectedPoint.insert(QStringLiteral("error"), wReply->errorString());
            Q_EMIT inspectedPointChanged();
            return;
        }
        const QJsonObject root = QJsonDocument::fromJson(wReply->readAll()).object();
        const QJsonObject cur = root.value(QStringLiteral("current")).toObject();
        const int wmo = cur.value(QStringLiteral("weather_code")).toInt();
        const bool isDay = cur.value(QStringLiteral("is_day")).toInt(1) != 0;
        const double tempC = cur.value(QStringLiteral("temperature_2m")).toDouble();
        const double windKmh = cur.value(QStringLiteral("wind_speed_10m")).toDouble();
        const int windDir = cur.value(QStringLiteral("wind_direction_10m")).toInt();
        const double pressHpa = cur.value(QStringLiteral("pressure_msl")).toDouble(1013.25);
        const double precipMm = cur.value(QStringLiteral("precipitation")).toDouble();
        const int humidity = cur.value(QStringLiteral("relative_humidity_2m")).toInt();

        m_inspectedPoint.insert(QStringLiteral("valid"), true);
        m_inspectedPoint.insert(QStringLiteral("timezone"),
                                root.value(QStringLiteral("timezone")).toString(QStringLiteral("auto")));
        m_inspectedPoint.insert(QStringLiteral("tempText"), formatTemp(tempC));
        m_inspectedPoint.insert(QStringLiteral("windText"),
                                QStringLiteral("%1 %2").arg(formatWind(windKmh),
                                                            WeatherUtils::windCompassDirection(windDir)));
        m_inspectedPoint.insert(QStringLiteral("pressureText"), formatPressure(pressHpa));
        m_inspectedPoint.insert(QStringLiteral("precipText"), formatPrecip(precipMm));
        m_inspectedPoint.insert(QStringLiteral("humidityText"), QStringLiteral("%1%").arg(humidity));
        m_inspectedPoint.insert(QStringLiteral("conditionText"), WeatherUtils::wmoToDescription(wmo));
        m_inspectedPoint.insert(QStringLiteral("iconName"), WeatherUtils::wmoToIconName(wmo, isDay));
        Q_EMIT inspectedPointChanged();
    });

    // 2. Free keyless reverse geocoding for human-readable place name
    QUrl gUrl(QStringLiteral("https://api.bigdatacloud.net/data/reverse-geocode-client"));
    QUrlQuery gq;
    gq.addQueryItem(QStringLiteral("latitude"), QString::number(lat, 'f', 4));
    gq.addQueryItem(QStringLiteral("longitude"), QString::number(lon, 'f', 4));
    gq.addQueryItem(QStringLiteral("localityLanguage"), QStringLiteral("en"));
    gUrl.setQuery(gq);

    QNetworkRequest gReq(gUrl);
    gReq.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
    QNetworkReply *gReply = m_nam->get(gReq);
    connect(gReply, &QNetworkReply::finished, this, [this, gReply, gen]() {
        gReply->deleteLater();
        if (gen != m_inspectGeneration || gReply->error() != QNetworkReply::NoError) {
            return;
        }
        const QJsonObject obj = QJsonDocument::fromJson(gReply->readAll()).object();
        QString city = obj.value(QStringLiteral("city")).toString().trimmed();
        if (city.isEmpty()) {
            city = obj.value(QStringLiteral("locality")).toString().trimmed();
        }
        if (city.isEmpty()) {
            city = obj.value(QStringLiteral("principalSubdivision")).toString().trimmed();
        }
        if (!city.isEmpty()) {
            m_inspectedPoint.insert(QStringLiteral("placeName"), city);
            m_inspectedPoint.insert(QStringLiteral("region"),
                                    obj.value(QStringLiteral("principalSubdivision")).toString().trimmed());
            m_inspectedPoint.insert(QStringLiteral("country"),
                                    obj.value(QStringLiteral("countryName")).toString().trimmed());
            m_inspectedPoint.insert(QStringLiteral("countryCode"),
                                    obj.value(QStringLiteral("countryCode")).toString().trimmed().toUpper());
            Q_EMIT inspectedPointChanged();
        }
    });
}

void WeatherController::clearInspectPoint()
{
    ++m_inspectGeneration;
    if (!m_inspectedPoint.isEmpty()) {
        m_inspectedPoint.clear();
        Q_EMIT inspectedPointChanged();
    }
}

void WeatherController::saveInspectedPointAsCity()
{
    if (!m_inspectedPoint.value(QStringLiteral("valid")).toBool()) {
        return;
    }
    LocationInfo loc;
    const double lat = m_inspectedPoint.value(QStringLiteral("latitude")).toDouble();
    const double lon = m_inspectedPoint.value(QStringLiteral("longitude")).toDouble();
    loc.id = QStringLiteral("pin_%1_%2").arg(lat, 0, 'f', 3).arg(lon, 0, 'f', 3);
    loc.name = m_inspectedPoint.value(QStringLiteral("placeName")).toString();
    loc.region = m_inspectedPoint.value(QStringLiteral("region")).toString();
    loc.country = m_inspectedPoint.value(QStringLiteral("country")).toString();
    loc.countryCode = m_inspectedPoint.value(QStringLiteral("countryCode")).toString();
    loc.latitude = lat;
    loc.longitude = lon;
    loc.timezone = m_inspectedPoint.value(QStringLiteral("timezone"), QStringLiteral("auto")).toString();
    addLocation(loc, true);
    clearInspectPoint();
}

void WeatherController::fetchGridForViewport(double north, double south, double east, double west)
{
    m_gridLoading = true;
    Q_EMIT gridLoadingChanged();

    m_openMeteo->fetchViewportGrid(
        north,
        south,
        east,
        west,
        12,
        14,
        m_secrets->openMeteoApiKey(),
        [this](const QVariantMap &grid, const QString &err) {
            m_gridLoading = false;
            Q_EMIT gridLoadingChanged();
            if (!err.isEmpty()) {
                Q_EMIT gridError(err);
                return;
            }
            Q_EMIT gridDataReady(grid);
        });
}

void WeatherController::fetchAirQualityGridForViewport(double north, double south, double east, double west)
{
    m_gridLoading = true;
    Q_EMIT gridLoadingChanged();

    m_openMeteo->fetchAirQualityGrid(
        north,
        south,
        east,
        west,
        7,
        9,
        [this](const QVariantMap &grid, const QString &err) {
            m_gridLoading = false;
            Q_EMIT gridLoadingChanged();
            if (!err.isEmpty()) {
                Q_EMIT gridError(err);
                return;
            }
            Q_EMIT airQualityGridReady(grid);
        });
}

void WeatherController::testOpenWeatherMapKey(const QString &apiKey)
{
    m_owmKeyTestOk = false;
    m_owmKeyTestMessage = QStringLiteral("Testing API key...");
    Q_EMIT owmKeyTestChanged();

    m_owm->testApiKey(apiKey, [this](bool ok, const QString &msg) {
        m_owmKeyTestOk = ok;
        m_owmKeyTestMessage = msg;
        Q_EMIT owmKeyTestChanged();
    });
}

void WeatherController::clearCaches()
{
    if (m_diskCache) {
        m_diskCache->clear();
    }
    TileImageProvider::clearMemoryCache();
    TileCache::clearAll();
    const QString tileDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
        + QStringLiteral("/plasmacast-tiles");
    QDir(tileDir).removeRecursively();
    QDir(snapshotDirectoryPath()).removeRecursively();
}

void WeatherController::openFullApp(const QString &page)
{
    QStringList args;
    if (!page.isEmpty()) {
        args << QStringLiteral("--page") << page;
    }

    // Try installed binary in PATH first, then ~/.local/bin fallback
    QString exe = QStandardPaths::findExecutable(QStringLiteral("plasmacast"));
    if (exe.isEmpty()) {
        const QString localBin = QDir::homePath() + QStringLiteral("/.local/bin/plasmacast");
        if (QFileInfo::exists(localBin)) {
            exe = localBin;
        }
    }
    if (!exe.isEmpty()) {
        QProcess::startDetached(exe, args);
    }
}

QString WeatherController::lastUpdatedLabel() const
{
    if (!m_current.valid || !m_current.updatedAt.isValid()) {
        return QStringLiteral("Not updated");
    }
    return WeatherUtils::formatClock(m_current.updatedAt, m_settings->use12HourClock(), true);
}

QString WeatherController::todaySunrise() const
{
    if (!m_dailyModel->items().isEmpty() && m_dailyModel->items().first().sunrise.isValid()) {
        return WeatherUtils::formatClock(m_dailyModel->items().first().sunrise, m_settings->use12HourClock(), true);
    }
    return QStringLiteral("--:--");
}

QString WeatherController::todaySunset() const
{
    if (!m_dailyModel->items().isEmpty() && m_dailyModel->items().first().sunset.isValid()) {
        return WeatherUtils::formatClock(m_dailyModel->items().first().sunset, m_settings->use12HourClock(), true);
    }
    return QStringLiteral("--:--");
}

double WeatherController::todayHighC() const
{
    if (!m_dailyModel->items().isEmpty()) {
        return m_dailyModel->items().first().tempMaxC;
    }
    return m_current.temperatureC;
}

double WeatherController::todayLowC() const
{
    if (!m_dailyModel->items().isEmpty()) {
        return m_dailyModel->items().first().tempMinC;
    }
    return m_current.temperatureC;
}

QVariantList WeatherController::hourlyChartTemps() const
{
    QVariantList list;
    const auto &items = m_hourlyModel->items();
    const int n = std::min<int>(static_cast<int>(items.size()), 24);
    list.reserve(n);
    for (int i = 0; i < n; ++i) {
        const double t = m_settings->isImperial()
            ? WeatherUtils::celsiusToFahrenheit(items.at(i).temperatureC)
            : items.at(i).temperatureC;
        list.append(std::round(t * 10.0) / 10.0);
    }
    return list;
}

QVariantList WeatherController::hourlyChartPrecipProb() const
{
    QVariantList list;
    const auto &items = m_hourlyModel->items();
    const int n = std::min<int>(static_cast<int>(items.size()), 24);
    list.reserve(n);
    for (int i = 0; i < n; ++i) {
        list.append(items.at(i).precipitationProb);
    }
    return list;
}

QVariantList WeatherController::hourlyChartLabels() const
{
    QVariantList list;
    const auto &items = m_hourlyModel->items();
    const int n = std::min<int>(static_cast<int>(items.size()), 24);
    const bool use12h = m_settings->use12HourClock();
    list.reserve(n);
    for (int i = 0; i < n; ++i) {
        list.append(i == 0 ? QStringLiteral("Now")
                           : WeatherUtils::formatClock(items.at(i).timestamp, use12h, false));
    }
    return list;
}

QVariantList WeatherController::hourlyChartSeries() const
{
    QVariantList list;
    const auto &items = m_hourlyModel->items();
    const auto &days = m_dailyModel->items();
    if (items.isEmpty()) {
        return list;
    }
    const bool imp = m_settings->isImperial();
    const bool use12h = m_settings->use12HourClock();
    const QDateTime startTs = items.first().timestamp;
    list.reserve(std::min<int>(static_cast<int>(items.size()), 49));

    // Map date -> sunrise/sunset formatted strings for exact markers
    QHash<QDate, QString> sunrises;
    QHash<QDate, QString> sunsets;
    for (const DailyForecast &d : days) {
        if (d.sunrise.isValid()) {
            sunrises.insert(d.date, WeatherUtils::formatClock(d.sunrise, use12h, true));
        }
        if (d.sunset.isValid()) {
            sunsets.insert(d.date, WeatherUtils::formatClock(d.sunset, use12h, true));
        }
    }

    for (int i = 0; i < items.size(); ++i) {
        const HourlyForecast &h = items.at(i);
        // Filter by real elapsed hours so 3-hourly providers (OpenWeatherMap)
        // cover exact 24h/48h windows instead of 3-day/5-day spans.
        const double hoursFromStart = (i == 0)
            ? 0.0
            : ((startTs.isValid() && h.timestamp.isValid())
                   ? (static_cast<double>(startTs.secsTo(h.timestamp)) / 3600.0)
                   : static_cast<double>(i));
        if (hoursFromStart > 48.01 || list.size() >= 49) {
            break;
        }
        const double temp = imp ? WeatherUtils::celsiusToFahrenheit(h.temperatureC) : h.temperatureC;
        const double feels = imp ? WeatherUtils::celsiusToFahrenheit(h.feelsLikeC) : h.feelsLikeC;
        const double wind = imp ? WeatherUtils::kmhToMph(h.windSpeedKmh) : h.windSpeedKmh;
        const double gust = imp ? WeatherUtils::kmhToMph(h.windGustsKmh) : h.windGustsKmh;
        const double precip = imp ? WeatherUtils::mmToInches(h.precipitationMm) : h.precipitationMm;
        const double press = imp ? WeatherUtils::hpaToInHg(h.pressureHpa) : h.pressureHpa;

        bool isSunrise = false;
        bool isSunset = false;
        if (i > 0) {
            const bool prevDay = items.at(i - 1).isDay;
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
            {QStringLiteral("sunriseLabel"), sunrises.value(d)},
            {QStringLiteral("sunsetLabel"), sunsets.value(d)},
        });
    }
    return list;
}

QString WeatherController::formatTemp(double tempC, bool withUnit) const
{
    const bool imp = m_settings->isImperial();
    const int val = qRound(imp ? WeatherUtils::celsiusToFahrenheit(tempC) : tempC);
    if (!withUnit) {
        return QStringLiteral("%1°").arg(val);
    }
    return QStringLiteral("%1°%2").arg(val).arg(imp ? QStringLiteral("F") : QStringLiteral("C"));
}

QString WeatherController::formatWind(double speedKmh) const
{
    if (m_settings->isImperial()) {
        return QStringLiteral("%1 mph").arg(qRound(WeatherUtils::kmhToMph(speedKmh)));
    }
    return QStringLiteral("%1 km/h").arg(qRound(speedKmh));
}

QString WeatherController::formatWindDirection(int degrees) const
{
    return WeatherUtils::windCompassDirection(degrees);
}

QString WeatherController::formatPressure(double hpa) const
{
    if (m_settings->isImperial()) {
        return QStringLiteral("%1 inHg").arg(WeatherUtils::hpaToInHg(hpa), 0, 'f', 2);
    }
    return QStringLiteral("%1 hPa").arg(qRound(hpa));
}

QString WeatherController::formatPrecip(double mm) const
{
    if (m_settings->isImperial()) {
        return QStringLiteral("%1 in").arg(WeatherUtils::mmToInches(mm), 0, 'f', 2);
    }
    return QStringLiteral("%1 mm").arg(mm, 0, 'f', 1);
}

QString WeatherController::formatVisibility(double km) const
{
    if (m_settings->isImperial()) {
        return QStringLiteral("%1 mi").arg(WeatherUtils::kmToMiles(km), 0, 'f', 1);
    }
    return QStringLiteral("%1 km").arg(km, 0, 'f', 1);
}

QString WeatherController::basemapUrlTemplate(bool isDarkUi) const
{
    const QString theme = m_settings->mapTheme();
    if (theme == QStringLiteral("osm")) {
        return QStringLiteral("https://tile.openstreetmap.org/{z}/{x}/{y}.png");
    }
    if (theme == QStringLiteral("satellite")) {
        return QStringLiteral(
            "https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{z}/{y}/{x}");
    }
    const bool useDark = (theme == QStringLiteral("dark"))
        || (theme == QStringLiteral("auto") && isDarkUi);
    if (useDark) {
        return QStringLiteral(
            "https://server.arcgisonline.com/ArcGIS/rest/services/Canvas/World_Dark_Gray_Base/MapServer/tile/{z}/{y}/{x}");
    }
    return QStringLiteral(
        "https://server.arcgisonline.com/ArcGIS/rest/services/World_Street_Map/MapServer/tile/{z}/{y}/{x}");
}

QString WeatherController::basemapOverlayUrlTemplate(bool isDarkUi) const
{
    const QString theme = m_settings->mapTheme();
    if (theme == QStringLiteral("osm")) {
        return {};
    }
    const bool useDark = (theme == QStringLiteral("dark"))
        || (theme == QStringLiteral("auto") && isDarkUi);
    if (useDark || theme == QStringLiteral("satellite")) {
        return QStringLiteral(
            "https://server.arcgisonline.com/ArcGIS/rest/services/Canvas/World_Dark_Gray_Reference/MapServer/tile/{z}/{y}/{x}");
    }
    return {};
}

QString WeatherController::basemapAttribution(bool isDarkUi) const
{
    const QString theme = m_settings->mapTheme();
    if (theme == QStringLiteral("osm")) {
        return QStringLiteral("© OpenStreetMap contributors");
    }
    Q_UNUSED(isDarkUi);
    return QStringLiteral("Tiles © Esri");
}

QString WeatherController::tileImageUrl(const QString &urlTemplate,
                                        int z,
                                        int x,
                                        int y,
                                        int maxNativeZoom) const
{
    if (urlTemplate.isEmpty()) {
        return {};
    }
    const QString encoded = QString::fromLatin1(
        urlTemplate.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    return QStringLiteral("image://plasmacasttiles/%1/%2/%3/%4/%5")
        .arg(QString::number(z),
             QString::number(x),
             QString::number(y),
             QString::number(maxNativeZoom),
             encoded);
}

QString WeatherController::wmsImageUrl(const QString &urlTemplate,
                                       const QString &bbox3857,
                                       int widthPx,
                                       int heightPx) const
{
    if (urlTemplate.isEmpty() || bbox3857.isEmpty() || widthPx <= 0 || heightPx <= 0) {
        return {};
    }
    QString resolved = urlTemplate;
    resolved.replace(QStringLiteral("{bbox3857}"), bbox3857);
    resolved.replace(QStringLiteral("{width}"), QString::number(widthPx));
    resolved.replace(QStringLiteral("{height}"), QString::number(heightPx));
    const QString encoded = QString::fromLatin1(
        resolved.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    return QStringLiteral("image://plasmacasttiles/direct/%1").arg(encoded);
}

} // namespace PlasmaCast
