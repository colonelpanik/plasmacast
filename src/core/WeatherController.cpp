#include "WeatherController.h"
#include "HttpUtils.h"
#include "OpenMeteoProvider.h"
#include "OpenWeatherMapProvider.h"
#include "SnapshotStore.h"
#include "TileCache.h"
#include "TileImageProvider.h"
#include "WeatherFormatter.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>
#include <cmath>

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
    , m_alertService(new AlertService(m_nam, this))
    , m_airQualityService(new AirQualityService(m_nam, this))
{
    const QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
        + QStringLiteral("/plasmacast-http");
    QDir().mkpath(cacheDir);
    m_diskCache->setCacheDirectory(cacheDir);
    m_diskCache->setMaximumCacheSize(32 * 1024 * 1024);
    m_nam->setCache(m_diskCache);
    m_geocoding->setNetworkAccessManager(m_nam);

    connect(m_alertService, &AlertService::alertsChanged, this, &WeatherController::alertsChanged);
    connect(m_alertService, &AlertService::alertsPersistRequested, this, &WeatherController::persistCurrentSnapshot);
    connect(m_airQualityService, &AirQualityService::aqiChanged, this, &WeatherController::aqiChanged);
    connect(m_airQualityService, &AirQualityService::aqiUpdatedForSnapshot, this, &WeatherController::persistCurrentSnapshot);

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
            m_alertService->clearAlerts();
            loadCachedSnapshot(loc);
            if (m_autoFetch) {
                refreshWeather();
                if (hadModels) {
                    fetchModelComparison();
                }
            }
        }
        if (m_autoFetch) {
            refreshSavedCitySummaries();
        }
    });

    connect(m_settings, &AppSettings::settingsChanged, this, [this]() {
        m_hourlyModel->setImperial(m_settings->isImperial());
        m_hourlyModel->setUse12HourClock(m_settings->use12HourClock());
        m_dailyModel->setImperial(m_settings->isImperial());
        m_dailyModel->setUse12HourClock(m_settings->use12HourClock());
        m_savedLocations->setImperial(m_settings->isImperial());
        m_savedLocations->setUse12HourClock(m_settings->use12HourClock());
        m_radarModel->setOwmLayer(m_settings->owmMapLayer());
        if (m_autoFetch) {
            syncRadarSourceForActiveCity();
            updateRefreshTimer();
        }
        Q_EMIT weatherChanged();
        Q_EMIT savedCityPinsChanged();
        if (m_autoFetch) {
            refreshWeather();
            if (!m_modelComparisonData.isEmpty()) {
                fetchModelComparison();
            }
        }
    });

    connect(m_secrets, &SecretStore::keysChanged, this, [this]() {
        m_radarModel->setOwmApiKey(m_secrets->openWeatherMapApiKey());
        if (m_autoFetch) {
            syncRadarSourceForActiveCity();
        }
        Q_EMIT secretsUpdated();
        if (m_autoFetch && m_settings->weatherProvider() == QStringLiteral("openweathermap")
            && !m_secrets->openWeatherMapApiKey().isEmpty()) {
            refreshWeather();
        }
    });

    connect(&m_refreshTimer, &QTimer::timeout, this, &WeatherController::refreshAll);

    m_clockTimer.setInterval(30 * 1000);
    connect(&m_clockTimer, &QTimer::timeout, this, [this]() {
        m_savedLocations->refreshLocalTimes();
        Q_EMIT savedCityPinsChanged();
    });

    syncModelsFromSettings();
    m_hourlyModel->setImperial(m_settings->isImperial());
    m_hourlyModel->setUse12HourClock(m_settings->use12HourClock());
    m_dailyModel->setImperial(m_settings->isImperial());
    m_dailyModel->setUse12HourClock(m_settings->use12HourClock());
    m_savedLocations->setImperial(m_settings->isImperial());
    m_savedLocations->setUse12HourClock(m_settings->use12HourClock());
    m_radarModel->setOwmApiKey(m_secrets->openWeatherMapApiKey());
    m_radarModel->setOwmLayer(m_settings->owmMapLayer());

    const auto seeded = SnapshotStore::loadSavedCitySummaries(m_settings->savedLocations());
    if (!seeded.isEmpty()) {
        m_savedLocations->setSummaries(seeded);
        Q_EMIT savedCityPinsChanged();
    }
    const LocationInfo initialLoc = m_settings->activeLocation();
    if (initialLoc.isValid()) {
        loadCachedSnapshot(initialLoc);
    }

    // Defer live timers and network fetches by one turn so QML callers (e.g. config dialogs)
    // can declare `autoFetch: false` with zero background polling.
    QTimer::singleShot(0, this, &WeatherController::startBackgroundServices);
}

void WeatherController::setAutoFetch(bool enabled)
{
    if (m_autoFetch == enabled) {
        return;
    }
    m_autoFetch = enabled;
    Q_EMIT autoFetchChanged();
    if (m_autoFetch) {
        startBackgroundServices();
    } else {
        m_refreshTimer.stop();
        m_clockTimer.stop();
    }
}

void WeatherController::startBackgroundServices()
{
    if (!m_autoFetch || m_backgroundStarted) {
        return;
    }
    m_backgroundStarted = true;
    m_clockTimer.start();
    syncRadarSourceForActiveCity();
    m_radarModel->refresh();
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
    if (location.isValid()) {
        const QString locOverride = m_settings->radarOverrideForLocation(location.id);
        if (!locOverride.isEmpty() && locOverride != QStringLiteral("auto")) {
            return locOverride;
        }
    }
    const QString globalPref = m_settings->radarSource();
    if (!globalPref.isEmpty() && globalPref != QStringLiteral("auto")) {
        return globalPref;
    }
    return MapLayerCatalog::detectBestFreeSource(location);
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
    const QString autoSrc = MapLayerCatalog::detectBestFreeSource(m_settings->activeLocation());
    return QStringLiteral("Auto (%1)").arg(MapLayerCatalog::sourceDisplayName(autoSrc));
}

QString WeatherController::fallbackRadarSource() const
{
    return MapLayerCatalog::fallbackRadarSource(
        m_settings->activeLocation(), resolvedRadarSource(), hasOwmApiKey());
}

QString WeatherController::fallbackRadarLabel() const
{
    const QString fb = fallbackRadarSource();
    return fb.isEmpty() ? QString()
                        : QStringLiteral("Switch to %1").arg(MapLayerCatalog::sourceDisplayName(fb));
}

QVariantList WeatherController::availableMapLayers() const
{
    return MapLayerCatalog::availableMapLayers(m_settings->activeLocation());
}

QVariantList WeatherController::radarSourceModel() const
{
    return MapLayerCatalog::radarSourceOptions(autoDetectedRadarLabel());
}

QVariantList WeatherController::overlayFramesForLayer(const QString &layerId) const
{
    const bool useOwm = m_settings->useOwmMapOverlays() && hasOwmApiKey();
    return MapLayerCatalog::overlayFramesForLayer(
        layerId, m_settings->activeLocation(), useOwm, m_secrets->openWeatherMapApiKey());
}

QString WeatherController::overlayAttributionForLayer(const QString &layerId) const
{
    const bool useOwm = m_settings->useOwmMapOverlays() && hasOwmApiKey();
    return MapLayerCatalog::overlayAttributionForLayer(layerId, m_settings->activeLocation(), useOwm);
}

QString WeatherController::openActionLabelForLayer(const QString &layerId) const
{
    return MapLayerCatalog::openActionLabelForLayer(layerId);
}

QVariantMap WeatherController::legendSpecForLayer(const QString &layerId) const
{
    const QString radarSrc = m_radarModel ? m_radarModel->activeSource() : QStringLiteral("rainviewer");
    return MapLayerCatalog::legendSpecForLayer(
        layerId, radarSrc, m_settings->activeLocation(), m_settings->isImperial());
}

void WeatherController::syncRadarSourceForActiveCity()
{
    m_radarModel->setActiveSource(resolvedRadarSource());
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
            m_errorString = (m_current.valid && m_showingCachedData)
                ? QStringLiteral("Offline — showing cached forecast from %1 (%2)").arg(lastUpdatedLabel(), err)
                : err;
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

        persistCurrentSnapshot();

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

    m_airQualityService->fetchForLocation(loc);
    fetchMinutely15Nowcast(loc);
    m_alertService->fetchForLocation(loc, m_settings->use12HourClock(), m_settings->notificationsEnabled());
}

QVariantList WeatherController::savedCityPins() const
{
    return m_savedLocations->mapPins();
}

bool WeatherController::loadCachedSnapshot(const LocationInfo &location)
{
    if (!location.isValid() || location.id.isEmpty()) {
        return false;
    }
    const WeatherSnapshot snap = SnapshotStore::load(location.id);
    if (!snap.valid) {
        return false;
    }

    m_current = snap.bundle.current;
    m_lastBundle = snap.bundle;
    m_showingCachedData = true;
    m_hourlyModel->setItems(snap.bundle.hourly);
    m_dailyModel->setItems(snap.bundle.daily);
    m_airQualityService->setCachedValues(snap.usAqi, snap.pm25);
    m_alertService->setCachedAlerts(snap.alerts);

    Q_EMIT weatherChanged();
    return true;
}

void WeatherController::persistCurrentSnapshot()
{
    const LocationInfo loc = m_settings->activeLocation();
    if (loc.isValid() && m_lastBundle.current.valid) {
        SnapshotStore::save(loc.id,
                            m_lastBundle,
                            m_airQualityService->currentUsAqi(),
                            m_airQualityService->currentPm25(),
                            m_alertService->activeAlerts());
    }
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

    QNetworkReply *reply = m_nam->get(HttpUtils::makeRequest(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, locs]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            return;
        }
        const auto summaries = WeatherFormatter::parseBatchedSummariesJson(reply->readAll(), locs);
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

void WeatherController::removeLocation(int index) { m_settings->removeLocation(index); }
void WeatherController::moveLocation(int fromIndex, int toIndex) { m_settings->moveLocation(fromIndex, toIndex); }
void WeatherController::selectLocation(int index) { m_settings->setActiveLocationIndex(index); }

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
    return WeatherFormatter::astronomyDetails(
        m_settings->activeLocation(),
        m_current,
        m_hourlyModel->items(),
        m_dailyModel->items(),
        m_settings->use12HourClock());
}

QString WeatherController::nextPrecipSummary() const
{
    return WeatherFormatter::nextPrecipSummary(
        m_minutely15Summary, m_hourlyModel->items(), m_settings->use12HourClock());
}

QString WeatherController::pressureTrendLabel() const
{
    return WeatherFormatter::pressureTrendLabel(
        m_current, m_hourlyModel->items(), m_settings->isImperial());
}

QString WeatherController::dewPointComfortLabel() const
{
    return WeatherFormatter::dewPointComfortLabel(
        m_current.dewPointC, m_current.temperatureC, m_current.humidity, m_settings->isImperial());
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

    QNetworkReply *reply = m_nam->get(HttpUtils::makeRequest(url));
    const QString locId = location.id;
    connect(reply, &QNetworkReply::finished, this, [this, reply, locId]() {
        reply->deleteLater();
        if (m_settings->activeLocation().id != locId || reply->error() != QNetworkReply::NoError) {
            return;
        }
        const QJsonObject m15 = QJsonDocument::fromJson(reply->readAll()).object()
                                    .value(QStringLiteral("minutely_15")).toObject();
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
            if (p >= 0.05 || s >= 0.03) {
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
                const QDateTime startDt = QDateTime::fromString(times.at(firstWetIdx).toString(), Qt::ISODate);
                m_minutely15Summary = QStringLiteral("%1 starting in ~%2 min (%3)")
                    .arg(kind).arg(firstWetIdx * 15).arg(WeatherUtils::formatClock(startDt, use12h, true));
            }
        } else {
            m_minutely15Summary.clear();
        }
        Q_EMIT minutely15Changed();
        Q_EMIT weatherChanged();
    });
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

    QNetworkReply *reply = m_nam->get(HttpUtils::makeRequest(url));
    const QString locId = loc.id;
    connect(reply, &QNetworkReply::finished, this, [this, reply, locId]() {
        reply->deleteLater();
        m_modelComparisonLoading = false;
        if (m_settings->activeLocation().id != locId) {
            Q_EMIT modelComparisonChanged();
            return;
        }
        if (reply->error() == QNetworkReply::NoError) {
            m_modelComparisonData = WeatherFormatter::parseModelComparisonJson(
                reply->readAll(), m_settings->isImperial(), m_settings->use12HourClock());
        }
        Q_EMIT modelComparisonChanged();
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

    QNetworkReply *reply = m_nam->get(HttpUtils::makeRequest(QUrl(QStringLiteral("https://get.geojs.io/v1/ip/geo.json"))));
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

    QUrl wUrl(QStringLiteral("https://api.open-meteo.com/v1/forecast"));
    QUrlQuery wq;
    wq.addQueryItem(QStringLiteral("latitude"), QString::number(lat, 'f', 4));
    wq.addQueryItem(QStringLiteral("longitude"), QString::number(lon, 'f', 4));
    wq.addQueryItem(QStringLiteral("current"),
                    QStringLiteral("temperature_2m,relative_humidity_2m,precipitation,weather_code,"
                                   "pressure_msl,wind_speed_10m,wind_direction_10m,is_day"));
    wq.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
    wUrl.setQuery(wq);

    QNetworkReply *wReply = m_nam->get(HttpUtils::makeRequest(wUrl));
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

        m_inspectedPoint.insert(QStringLiteral("valid"), true);
        m_inspectedPoint.insert(QStringLiteral("timezone"),
                                root.value(QStringLiteral("timezone")).toString(QStringLiteral("auto")));
        m_inspectedPoint.insert(QStringLiteral("tempText"), formatTemp(cur.value(QStringLiteral("temperature_2m")).toDouble()));
        m_inspectedPoint.insert(QStringLiteral("windText"),
                                QStringLiteral("%1 %2").arg(formatWind(cur.value(QStringLiteral("wind_speed_10m")).toDouble()),
                                                            WeatherUtils::windCompassDirection(cur.value(QStringLiteral("wind_direction_10m")).toInt())));
        m_inspectedPoint.insert(QStringLiteral("pressureText"), formatPressure(cur.value(QStringLiteral("pressure_msl")).toDouble(1013.25)));
        m_inspectedPoint.insert(QStringLiteral("precipText"), formatPrecip(cur.value(QStringLiteral("precipitation")).toDouble()));
        m_inspectedPoint.insert(QStringLiteral("humidityText"), QStringLiteral("%1%").arg(cur.value(QStringLiteral("relative_humidity_2m")).toInt()));
        m_inspectedPoint.insert(QStringLiteral("conditionText"), WeatherUtils::wmoToDescription(wmo));
        m_inspectedPoint.insert(QStringLiteral("iconName"), WeatherUtils::wmoToIconName(wmo, isDay));
        Q_EMIT inspectedPointChanged();
    });

    QUrl gUrl(QStringLiteral("https://api.bigdatacloud.net/data/reverse-geocode-client"));
    QUrlQuery gq;
    gq.addQueryItem(QStringLiteral("latitude"), QString::number(lat, 'f', 4));
    gq.addQueryItem(QStringLiteral("longitude"), QString::number(lon, 'f', 4));
    gq.addQueryItem(QStringLiteral("localityLanguage"), QStringLiteral("en"));
    gUrl.setQuery(gq);

    QNetworkReply *gReply = m_nam->get(HttpUtils::makeRequest(gUrl));
    connect(gReply, &QNetworkReply::finished, this, [this, gReply, gen]() {
        gReply->deleteLater();
        if (gen != m_inspectGeneration || gReply->error() != QNetworkReply::NoError) {
            return;
        }
        const QJsonObject obj = QJsonDocument::fromJson(gReply->readAll()).object();
        QString city = obj.value(QStringLiteral("city")).toString().trimmed();
        if (city.isEmpty()) city = obj.value(QStringLiteral("locality")).toString().trimmed();
        if (city.isEmpty()) city = obj.value(QStringLiteral("principalSubdivision")).toString().trimmed();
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
        north, south, east, west, 12, 14, m_secrets->openMeteoApiKey(),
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
        north, south, east, west, 7, 9,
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

void WeatherController::fetchSteeringWindGridForViewport(double north, double south, double east, double west)
{
    // Silent lazy fetch for 700 hPa radar steering prior (gracefully degrades if offline/busy)
    m_openMeteo->fetchSteeringWindGrid(
        north, south, east, west, 5, 5, m_secrets->openMeteoApiKey(),
        [this](const QVariantMap &grid, const QString &err) {
            if (err.isEmpty() && !grid.isEmpty()) {
                Q_EMIT steeringWindGridReady(grid);
            }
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
    SnapshotStore::clearAll();
}

void WeatherController::openFullApp(const QString &page)
{
    QStringList args;
    if (!page.isEmpty()) {
        args << QStringLiteral("--page") << page;
    }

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
    return !m_dailyModel->items().isEmpty() ? m_dailyModel->items().first().tempMaxC : m_current.temperatureC;
}

double WeatherController::todayLowC() const
{
    return !m_dailyModel->items().isEmpty() ? m_dailyModel->items().first().tempMinC : m_current.temperatureC;
}

QVariantList WeatherController::hourlyChartSeries() const
{
    return WeatherFormatter::hourlyChartSeries(
        m_hourlyModel->items(), m_dailyModel->items(), m_settings->isImperial(), m_settings->use12HourClock());
}

QString WeatherController::formatTemp(double tempC, bool withUnit) const
{
    return WeatherFormatter::formatTemp(tempC, m_settings->isImperial(), withUnit);
}

QString WeatherController::formatWind(double speedKmh) const
{
    return WeatherFormatter::formatWind(speedKmh, m_settings->isImperial());
}

QString WeatherController::formatWindDirection(int degrees) const
{
    return WeatherUtils::windCompassDirection(degrees);
}

QString WeatherController::formatPressure(double hpa) const
{
    return WeatherFormatter::formatPressure(hpa, m_settings->isImperial());
}

QString WeatherController::formatPrecip(double mm) const
{
    return WeatherFormatter::formatPrecip(mm, m_settings->isImperial());
}

QString WeatherController::formatVisibility(double km) const
{
    return WeatherFormatter::formatVisibility(km, m_settings->isImperial());
}

QString WeatherController::basemapUrlTemplate(bool isDarkUi) const
{
    return MapLayerCatalog::basemapUrlTemplate(m_settings->mapTheme(), isDarkUi);
}

QString WeatherController::basemapOverlayUrlTemplate(bool isDarkUi) const
{
    return MapLayerCatalog::basemapOverlayUrlTemplate(m_settings->mapTheme(), isDarkUi);
}

QString WeatherController::basemapAttribution(bool isDarkUi) const
{
    Q_UNUSED(isDarkUi);
    return MapLayerCatalog::basemapAttribution(m_settings->mapTheme());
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
