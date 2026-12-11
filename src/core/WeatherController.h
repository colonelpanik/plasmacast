#pragma once

#include "AppSettings.h"
#include "GeocodingService.h"
#include "RadarTimelineModel.h"
#include "SecretStore.h"
#include "WeatherModels.h"
#include "WeatherTypes.h"

#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class QNetworkAccessManager;
class QNetworkDiskCache;

namespace PlasmaCast {

class OpenMeteoProvider;
class OpenWeatherMapProvider;

class WeatherController : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(PlasmaCast::AppSettings *settings READ settings CONSTANT)
    Q_PROPERTY(PlasmaCast::SecretStore *secrets READ secrets CONSTANT)
    Q_PROPERTY(PlasmaCast::GeocodingService *geocoding READ geocoding CONSTANT)
    Q_PROPERTY(PlasmaCast::SavedLocationsModel *savedLocations READ savedLocations CONSTANT)
    Q_PROPERTY(PlasmaCast::HourlyForecastModel *hourlyModel READ hourlyModel CONSTANT)
    Q_PROPERTY(PlasmaCast::DailyForecastModel *dailyModel READ dailyModel CONSTANT)
    Q_PROPERTY(PlasmaCast::RadarTimelineModel *radarModel READ radarModel CONSTANT)

    Q_PROPERTY(PlasmaCast::LocationInfo activeLocation READ activeLocation NOTIFY activeLocationChanged)
    Q_PROPERTY(PlasmaCast::CurrentWeather currentWeather READ currentWeather NOTIFY weatherChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)
    Q_PROPERTY(QString lastUpdatedLabel READ lastUpdatedLabel NOTIFY weatherChanged)
    Q_PROPERTY(QString todaySunrise READ todaySunrise NOTIFY weatherChanged)
    Q_PROPERTY(QString todaySunset READ todaySunset NOTIFY weatherChanged)
    Q_PROPERTY(double todayHighC READ todayHighC NOTIFY weatherChanged)
    Q_PROPERTY(double todayLowC READ todayLowC NOTIFY weatherChanged)
    Q_PROPERTY(QVariantList hourlyChartTemps READ hourlyChartTemps NOTIFY weatherChanged)
    Q_PROPERTY(QVariantList hourlyChartPrecipProb READ hourlyChartPrecipProb NOTIFY weatherChanged)
    Q_PROPERTY(QVariantList hourlyChartLabels READ hourlyChartLabels NOTIFY weatherChanged)
    Q_PROPERTY(QVariantList hourlyChartSeries READ hourlyChartSeries NOTIFY weatherChanged)
    Q_PROPERTY(QString pressureTrendLabel READ pressureTrendLabel NOTIFY weatherChanged)
    Q_PROPERTY(QString dewPointComfortLabel READ dewPointComfortLabel NOTIFY weatherChanged)
    Q_PROPERTY(QVariantList minutely15Precip READ minutely15Precip NOTIFY minutely15Changed)
    Q_PROPERTY(bool hasMinutely15Precip READ hasMinutely15Precip NOTIFY minutely15Changed)
    Q_PROPERTY(QVariantMap airQualityDetails READ airQualityDetails NOTIFY aqiChanged)
    Q_PROPERTY(QVariantMap modelComparisonData READ modelComparisonData NOTIFY modelComparisonChanged)
    Q_PROPERTY(bool modelComparisonLoading READ modelComparisonLoading NOTIFY modelComparisonChanged)
    Q_PROPERTY(bool gridLoading READ gridLoading NOTIFY gridLoadingChanged)
    Q_PROPERTY(QString owmKeyTestMessage READ owmKeyTestMessage NOTIFY owmKeyTestChanged)
    Q_PROPERTY(bool owmKeyTestOk READ owmKeyTestOk NOTIFY owmKeyTestChanged)
    Q_PROPERTY(bool hasOwmApiKey READ hasOwmApiKey NOTIFY secretsUpdated)
    Q_PROPERTY(QString activeCityRadarChoice READ activeCityRadarChoice NOTIFY radarSelectionChanged)
    Q_PROPERTY(QString resolvedRadarSource READ resolvedRadarSource NOTIFY radarSelectionChanged)
    Q_PROPERTY(QString autoDetectedRadarLabel READ autoDetectedRadarLabel NOTIFY radarSelectionChanged)
    Q_PROPERTY(QString fallbackRadarSource READ fallbackRadarSource NOTIFY radarSelectionChanged)
    Q_PROPERTY(QString fallbackRadarLabel READ fallbackRadarLabel NOTIFY radarSelectionChanged)
    Q_PROPERTY(QVariantList lightningFrames READ lightningFrames NOTIFY radarSelectionChanged)
    Q_PROPERTY(QVariantList availableMapLayers READ availableMapLayers NOTIFY radarSelectionChanged)
    Q_PROPERTY(QString moonPhaseLabel READ moonPhaseLabel NOTIFY weatherChanged)
    Q_PROPERTY(QVariantMap astronomyDetails READ astronomyDetails NOTIFY weatherChanged)
    Q_PROPERTY(QString nextPrecipSummary READ nextPrecipSummary NOTIFY weatherChanged)
    Q_PROPERTY(int currentUsAqi READ currentUsAqi NOTIFY aqiChanged)
    Q_PROPERTY(QString currentAqiCategory READ currentAqiCategory NOTIFY aqiChanged)
    Q_PROPERTY(double currentPm25 READ currentPm25 NOTIFY aqiChanged)
    Q_PROPERTY(QVariantList activeAlerts READ activeAlerts NOTIFY alertsChanged)
    Q_PROPERTY(int alertCount READ alertCount NOTIFY alertsChanged)
    Q_PROPERTY(QVariantMap inspectedPoint READ inspectedPoint NOTIFY inspectedPointChanged)
    Q_PROPERTY(bool detectingLocation READ detectingLocation NOTIFY detectingLocationChanged)
    Q_PROPERTY(QString detectLocationError READ detectLocationError NOTIFY detectingLocationChanged)
    Q_PROPERTY(bool showingCachedData READ showingCachedData NOTIFY weatherChanged)
    Q_PROPERTY(QVariantList savedCityPins READ savedCityPins NOTIFY savedCityPinsChanged)

public:
    explicit WeatherController(QObject *parent = nullptr);

    AppSettings *settings() const { return m_settings; }
    SecretStore *secrets() const { return m_secrets; }
    GeocodingService *geocoding() const { return m_geocoding; }
    SavedLocationsModel *savedLocations() const { return m_savedLocations; }
    HourlyForecastModel *hourlyModel() const { return m_hourlyModel; }
    DailyForecastModel *dailyModel() const { return m_dailyModel; }
    RadarTimelineModel *radarModel() const { return m_radarModel; }

    LocationInfo activeLocation() const { return m_settings->activeLocation(); }
    CurrentWeather currentWeather() const { return m_current; }
    bool loading() const { return m_loading; }
    QString errorString() const { return m_errorString; }
    QString lastUpdatedLabel() const;
    QString todaySunrise() const;
    QString todaySunset() const;
    double todayHighC() const;
    double todayLowC() const;
    QVariantList hourlyChartTemps() const;
    QVariantList hourlyChartPrecipProb() const;
    QVariantList hourlyChartLabels() const;
    QVariantList hourlyChartSeries() const;
    QString pressureTrendLabel() const;
    QString dewPointComfortLabel() const;
    QVariantList minutely15Precip() const { return m_minutely15Precip; }
    bool hasMinutely15Precip() const { return m_hasMinutely15Precip; }
    QVariantMap airQualityDetails() const { return m_airQualityDetails; }
    QVariantMap modelComparisonData() const { return m_modelComparisonData; }
    bool modelComparisonLoading() const { return m_modelComparisonLoading; }
    bool gridLoading() const { return m_gridLoading; }
    QString owmKeyTestMessage() const { return m_owmKeyTestMessage; }
    bool owmKeyTestOk() const { return m_owmKeyTestOk; }
    bool hasOwmApiKey() const { return !m_secrets->openWeatherMapApiKey().isEmpty(); }
    QString activeCityRadarChoice() const;
    QString resolvedRadarSource() const;
    QString autoDetectedRadarLabel() const;
    QString fallbackRadarSource() const;
    QString fallbackRadarLabel() const;
    QVariantList lightningFrames() const;
    QVariantList availableMapLayers() const;
    QString moonPhaseLabel() const;
    QVariantMap astronomyDetails() const;
    QString nextPrecipSummary() const;
    int currentUsAqi() const { return m_currentUsAqi; }
    QString currentAqiCategory() const;
    double currentPm25() const { return m_currentPm25; }
    QVariantList activeAlerts() const { return m_activeAlerts; }
    int alertCount() const { return static_cast<int>(m_activeAlerts.size()); }
    QVariantMap inspectedPoint() const { return m_inspectedPoint; }
    bool detectingLocation() const { return m_detectingLocation; }
    QString detectLocationError() const { return m_detectLocationError; }
    bool showingCachedData() const { return m_showingCachedData; }
    QVariantList savedCityPins() const;

    static QHash<QString, CityWeatherSummary> parseBatchedSummariesJson(
        const QByteArray &jsonData, const QVector<LocationInfo> &locations);
    static QVariantList parseEcccAlertsJson(
        const QByteArray &jsonData, const QString &fallbackArea, bool use12h);
    static QVariantMap parseModelComparisonJson(
        const QByteArray &jsonData, bool imperial, bool use12h);

    Q_INVOKABLE void refreshWeather();
    Q_INVOKABLE void refreshAll();
    Q_INVOKABLE void refreshSavedCitySummaries();
    Q_INVOKABLE void fetchModelComparison();
    Q_INVOKABLE void addLocation(const PlasmaCast::LocationInfo &location, bool makeActive = true);
    Q_INVOKABLE void addSearchResult(int searchIndex);
    Q_INVOKABLE void removeLocation(int index);
    Q_INVOKABLE void moveLocation(int fromIndex, int toIndex);
    Q_INVOKABLE void selectLocation(int index);
    Q_INVOKABLE void cycleLocation(int delta);
    Q_INVOKABLE void detectCurrentLocation();
    Q_INVOKABLE void inspectMapPoint(double lat, double lon);
    Q_INVOKABLE void clearInspectPoint();
    Q_INVOKABLE void saveInspectedPointAsCity();
    Q_INVOKABLE void setRadarSourceForActiveCity(const QString &source);
    Q_INVOKABLE QString resolveRadarSource(const PlasmaCast::LocationInfo &location) const;
    Q_INVOKABLE QVariantList overlayFramesForLayer(const QString &layerId) const;
    Q_INVOKABLE QString overlayAttributionForLayer(const QString &layerId) const;
    Q_INVOKABLE void fetchGridForViewport(double north, double south, double east, double west);
    Q_INVOKABLE void fetchAirQualityGridForViewport(double north, double south, double east, double west);
    Q_INVOKABLE void testOpenWeatherMapKey(const QString &apiKey);
    Q_INVOKABLE void clearCaches();
    Q_INVOKABLE void openFullApp(const QString &page = QString());

    // Formatting helpers respecting metric / imperial setting
    Q_INVOKABLE QString formatTemp(double tempC, bool withUnit = true) const;
    Q_INVOKABLE QString formatWind(double speedKmh) const;
    Q_INVOKABLE QString formatWindDirection(int degrees) const;
    Q_INVOKABLE QString formatPressure(double hpa) const;
    Q_INVOKABLE QString formatPrecip(double mm) const;
    Q_INVOKABLE QString formatVisibility(double km) const;
    Q_INVOKABLE QString basemapUrlTemplate(bool isDarkUi) const;
    Q_INVOKABLE QString basemapOverlayUrlTemplate(bool isDarkUi) const;
    Q_INVOKABLE QString basemapAttribution(bool isDarkUi) const;
    Q_INVOKABLE QString tileImageUrl(const QString &urlTemplate, int z, int x, int y, int maxNativeZoom = 18) const;
    Q_INVOKABLE QString wmsImageUrl(const QString &urlTemplate, const QString &bbox3857, int widthPx, int heightPx) const;

Q_SIGNALS:
    void activeLocationChanged();
    void weatherChanged();
    void loadingChanged();
    void errorChanged();
    void gridLoadingChanged();
    void gridDataReady(const QVariantMap &gridData);
    void airQualityGridReady(const QVariantMap &gridData);
    void gridError(const QString &error);
    void owmKeyTestChanged();
    void secretsUpdated();
    void radarSelectionChanged();
    void periodicRefreshTriggered();
    void aqiChanged();
    void alertsChanged();
    void inspectedPointChanged();
    void detectingLocationChanged();
    void savedCityPinsChanged();
    void minutely15Changed();
    void modelComparisonChanged();

private:
    void syncModelsFromSettings();
    void syncRadarSourceForActiveCity();
    void updateRefreshTimer();
    void fetchCurrentAqi(const LocationInfo &location);
    void fetchMinutely15Nowcast(const LocationInfo &location);
    void fetchActiveAlerts(const LocationInfo &location);
    void enrichMeteoalarmCapDetails(const QString &locId, const QString &capUrl);
    void persistActiveAlertsToSnapshot();
    void sendDesktopNotification(const QString &title, const QString &body, bool urgent);
    static QString snapshotDirectoryPath();
    static QString snapshotFilePathForId(const QString &locationId);
    bool loadCachedSnapshot(const LocationInfo &location);
    void saveCachedSnapshot(const LocationInfo &location, const WeatherBundle &bundle, int usAqi, double pm25);
    void seedSavedCitySummariesFromSnapshots();

    QNetworkAccessManager *m_nam = nullptr;
    QNetworkDiskCache *m_diskCache = nullptr;

    AppSettings *m_settings = nullptr;
    SecretStore *m_secrets = nullptr;
    GeocodingService *m_geocoding = nullptr;
    SavedLocationsModel *m_savedLocations = nullptr;
    HourlyForecastModel *m_hourlyModel = nullptr;
    DailyForecastModel *m_dailyModel = nullptr;
    RadarTimelineModel *m_radarModel = nullptr;
    OpenMeteoProvider *m_openMeteo = nullptr;
    OpenWeatherMapProvider *m_owm = nullptr;

    QTimer m_refreshTimer;
    QTimer m_clockTimer;
    LocationInfo m_lastFetchedLocation;
    CurrentWeather m_current;
    WeatherBundle m_lastBundle;
    bool m_showingCachedData = false;
    bool m_loading = false;
    bool m_gridLoading = false;
    QString m_errorString;
    QString m_owmKeyTestMessage;
    bool m_owmKeyTestOk = false;

    int m_currentUsAqi = -1;
    double m_currentPm25 = 0.0;
    QVariantMap m_airQualityDetails;
    QVariantList m_minutely15Precip;
    bool m_hasMinutely15Precip = false;
    QString m_minutely15Summary;
    QVariantMap m_modelComparisonData;
    bool m_modelComparisonLoading = false;
    QString m_modelComparisonLocId;
    QVariantList m_activeAlerts;
    QSet<QString> m_notifiedAlertIds;
    QVariantMap m_inspectedPoint;
    int m_inspectGeneration = 0;
    bool m_detectingLocation = false;
    QString m_detectLocationError;
};

} // namespace PlasmaCast
