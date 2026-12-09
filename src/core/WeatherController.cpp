#include "WeatherController.h"
#include "OpenMeteoProvider.h"
#include "OpenWeatherMapProvider.h"
#include "TileImageProvider.h"

#include <QDir>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QProcess>
#include <QStandardPaths>
#include <QTimeZone>
#include <QUrl>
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
        const LocationInfo loc = m_settings->activeLocation();
        if (loc.isValid() && !(loc == m_lastFetchedLocation)) {
            refreshWeather();
        }
    });

    connect(m_settings, &AppSettings::settingsChanged, this, [this]() {
        m_hourlyModel->setImperial(m_settings->isImperial());
        m_dailyModel->setImperial(m_settings->isImperial());
        m_radarModel->setOwmLayer(m_settings->owmMapLayer());
        syncRadarSourceForActiveCity();
        updateRefreshTimer();
        Q_EMIT weatherChanged();
        refreshWeather();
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

    syncModelsFromSettings();
    m_hourlyModel->setImperial(m_settings->isImperial());
    m_dailyModel->setImperial(m_settings->isImperial());
    m_radarModel->setOwmApiKey(m_secrets->openWeatherMapApiKey());
    m_radarModel->setOwmLayer(m_settings->owmMapLayer());
    syncRadarSourceForActiveCity();
    m_radarModel->refresh();

    updateRefreshTimer();
    refreshWeather();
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

    // 3. Auto mode: if user supplied an OWM API key, make OWM the default
    if (hasOwmApiKey()) {
        return QStringLiteral("owm");
    }

    // 4. Otherwise pick the best free, non-rate-limited regional provider for the city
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
    const QString autoSrc = hasOwmApiKey()
        ? QStringLiteral("owm")
        : RadarTimelineModel::detectBestFreeSource(loc);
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
        frames = RadarTimelineModel::buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_PrecipRate"), nowUtc);
    } else if (layerId == QStringLiteral("pressure")) {
        frames = RadarTimelineModel::buildGeoMetGdpsFrames(
            QStringLiteral("GDPS_15km_Pressure_MSL"),
            nowUtc,
            {QStringLiteral("GDPS_15km_Pressure_MSL-Contour"), QStringLiteral("GDPS_15km_HighLowPressure_MSL")});
    } else if (layerId == QStringLiteral("humidity")) {
        frames = RadarTimelineModel::buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_RelativeHumidity_2m"), nowUtc);
    } else if (layerId == QStringLiteral("temp")) {
        frames = RadarTimelineModel::buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_AirTemp_2m"), nowUtc);
    } else if (layerId == QStringLiteral("clouds")) {
        frames = RadarTimelineModel::buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_TotalCloudCover"), nowUtc);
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

    auto handleResult = [this](const WeatherBundle &bundle, const QString &err) {
        m_loading = false;
        Q_EMIT loadingChanged();

        if (!err.isEmpty()) {
            m_errorString = err;
            Q_EMIT errorChanged();
            return;
        }

        if (!m_errorString.isEmpty()) {
            m_errorString.clear();
            Q_EMIT errorChanged();
        }

        m_current = bundle.current;
        m_hourlyModel->setItems(bundle.hourly);
        m_dailyModel->setItems(bundle.daily);
        Q_EMIT weatherChanged();
    };

    if (m_settings->weatherProvider() == QStringLiteral("openweathermap")) {
        m_owm->fetchWeather(loc, m_secrets->openWeatherMapApiKey(), handleResult);
    } else {
        m_openMeteo->fetchWeather(loc, m_secrets->openMeteoApiKey(), handleResult);
    }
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

void WeatherController::selectLocation(int index)
{
    m_settings->setActiveLocationIndex(index);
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
    const QString tileDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
        + QStringLiteral("/plasmacast-tiles");
    QDir(tileDir).removeRecursively();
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
    return m_current.updatedAt.toString(QStringLiteral("HH:mm"));
}

QString WeatherController::todaySunrise() const
{
    if (!m_dailyModel->items().isEmpty() && m_dailyModel->items().first().sunrise.isValid()) {
        return m_dailyModel->items().first().sunrise.toString(QStringLiteral("HH:mm"));
    }
    return QStringLiteral("--:--");
}

QString WeatherController::todaySunset() const
{
    if (!m_dailyModel->items().isEmpty() && m_dailyModel->items().first().sunset.isValid()) {
        return m_dailyModel->items().first().sunset.toString(QStringLiteral("HH:mm"));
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
    list.reserve(n);
    for (int i = 0; i < n; ++i) {
        list.append(i == 0 ? QStringLiteral("Now")
                           : items.at(i).timestamp.toString(QStringLiteral("HH:00")));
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

} // namespace PlasmaCast
