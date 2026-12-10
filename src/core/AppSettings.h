#pragma once

#include "WeatherTypes.h"

#include <KConfigWatcher>
#include <KSharedConfig>
#include <QHash>
#include <QObject>
#include <QString>
#include <QVector>
#include <QtQml/qqmlregistration.h>

namespace PlasmaCast {

class AppSettings : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by WeatherController")
    Q_PROPERTY(QString unitSystem READ unitSystem WRITE setUnitSystem NOTIFY settingsChanged)
    Q_PROPERTY(bool isImperial READ isImperial NOTIFY settingsChanged)
    Q_PROPERTY(int refreshIntervalMinutes READ refreshIntervalMinutes WRITE setRefreshIntervalMinutes NOTIFY settingsChanged)
    Q_PROPERTY(QString weatherProvider READ weatherProvider WRITE setWeatherProvider NOTIFY settingsChanged)
    Q_PROPERTY(QString radarSource READ radarSource WRITE setRadarSource NOTIFY settingsChanged)
    Q_PROPERTY(QString owmMapLayer READ owmMapLayer WRITE setOwmMapLayer NOTIFY settingsChanged)
    Q_PROPERTY(bool useOwmMapOverlays READ useOwmMapOverlays WRITE setUseOwmMapOverlays NOTIFY settingsChanged)
    Q_PROPERTY(QString mapTheme READ mapTheme WRITE setMapTheme NOTIFY settingsChanged)
    Q_PROPERTY(bool notificationsEnabled READ notificationsEnabled WRITE setNotificationsEnabled NOTIFY settingsChanged)
    Q_PROPERTY(bool use12HourClock READ use12HourClock WRITE setUse12HourClock NOTIFY settingsChanged)
    Q_PROPERTY(double lastMapZoom READ lastMapZoom WRITE setLastMapZoom NOTIFY mapStateChanged)
    Q_PROPERTY(double lastMapOpacity READ lastMapOpacity WRITE setLastMapOpacity NOTIFY mapStateChanged)
    Q_PROPERTY(QString lastMapLayer READ lastMapLayer WRITE setLastMapLayer NOTIFY mapStateChanged)
    Q_PROPERTY(int activeLocationIndex READ activeLocationIndex WRITE setActiveLocationIndex NOTIFY locationsChanged)

public:
    explicit AppSettings(QObject *parent = nullptr);

    QString unitSystem() const { return m_unitSystem; }
    void setUnitSystem(const QString &unitSystem);

    bool isImperial() const { return m_unitSystem == QStringLiteral("imperial"); }

    int refreshIntervalMinutes() const { return m_refreshIntervalMinutes; }
    void setRefreshIntervalMinutes(int minutes);

    QString weatherProvider() const { return m_weatherProvider; }
    void setWeatherProvider(const QString &provider);

    QString radarSource() const { return m_radarSource; }
    void setRadarSource(const QString &source);

    QString owmMapLayer() const { return m_owmMapLayer; }
    void setOwmMapLayer(const QString &layer);

    bool useOwmMapOverlays() const { return m_useOwmMapOverlays; }
    void setUseOwmMapOverlays(bool enabled);

    QString mapTheme() const { return m_mapTheme; }
    void setMapTheme(const QString &theme);

    bool notificationsEnabled() const { return m_notificationsEnabled; }
    void setNotificationsEnabled(bool enabled);

    bool use12HourClock() const { return m_use12HourClock; }
    void setUse12HourClock(bool use12h);

    double lastMapZoom() const { return m_lastMapZoom; }
    void setLastMapZoom(double zoom);

    double lastMapOpacity() const { return m_lastMapOpacity; }
    void setLastMapOpacity(double opacity);

    QString lastMapLayer() const { return m_lastMapLayer; }
    void setLastMapLayer(const QString &layer);

    const QVector<LocationInfo> &savedLocations() const { return m_locations; }
    int activeLocationIndex() const { return m_activeLocationIndex; }
    LocationInfo activeLocation() const;

    void setActiveLocationIndex(int index);
    bool addLocation(const LocationInfo &location, bool makeActive = true);
    void removeLocation(int index);
    bool moveLocation(int fromIndex, int toIndex);

    QString radarOverrideForLocation(const QString &locationId) const;
    void setRadarOverrideForLocation(const QString &locationId, const QString &source);

Q_SIGNALS:
    void settingsChanged();
    void mapStateChanged();
    void locationsChanged();

private:
    void loadFromConfig();
    void saveSettings();
    void saveLocations();

    KSharedConfig::Ptr m_config;
    KConfigWatcher::Ptr m_watcher;

    QString m_unitSystem = QStringLiteral("metric");
    int m_refreshIntervalMinutes = 30;
    QString m_weatherProvider = QStringLiteral("open-meteo");
    QString m_radarSource = QStringLiteral("auto");
    QString m_owmMapLayer = QStringLiteral("precipitation_new");
    bool m_useOwmMapOverlays = false;
    QString m_mapTheme = QStringLiteral("auto");
    bool m_notificationsEnabled = true;
    bool m_use12HourClock = false;
    double m_lastMapZoom = 6.0;
    double m_lastMapOpacity = 0.76;
    QString m_lastMapLayer = QStringLiteral("radar");

    QVector<LocationInfo> m_locations;
    int m_activeLocationIndex = 0;
    QHash<QString, QString> m_locationRadarOverrides;
};

} // namespace PlasmaCast
