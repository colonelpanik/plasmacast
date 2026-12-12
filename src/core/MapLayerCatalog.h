#pragma once

#include "WeatherTypes.h"

#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

namespace PlasmaCast {

struct RadarFrame {
    QDateTime timestampUtc;
    QString label;
    QString tileUrlTemplate;
    QStringList extraTileUrlTemplates;
    QString nwpTileUrlTemplate;
    QString nwpNextTileUrlTemplate;
    double nwpHourFraction = 0.0;
    int nwpMaxNativeZoom = 6;
    int maxNativeZoom = 7;
    QString source;
    bool isForecast = false;
    QString forecastKind; // "" (observed) | "model" (HRRR/DWD RV) | "blend" (STEPS Radar+NWP) | "advect" (pure optical-flow)
    int forecastOffsetMinutes = 0;
};

namespace GeoRegion {

inline bool isUs(const LocationInfo &loc)
{
    const QString cc = loc.countryCode.trimmed().toUpper();
    return (cc == QStringLiteral("US") || cc == QStringLiteral("PR"))
        || (cc.isEmpty() && loc.latitude >= 24.0 && loc.latitude <= 50.0
            && loc.longitude >= -126.0 && loc.longitude <= -66.0);
}

inline bool isCanada(const LocationInfo &loc)
{
    return loc.countryCode.trimmed().toUpper() == QStringLiteral("CA");
}

inline bool isFinland(const LocationInfo &loc)
{
    const QString cc = loc.countryCode.trimmed().toUpper();
    return cc == QStringLiteral("FI")
        || (cc.isEmpty() && loc.latitude >= 59.0 && loc.latitude <= 70.5
            && loc.longitude >= 19.5 && loc.longitude <= 32.0);
}

inline bool isDwdCore(const LocationInfo &loc)
{
    return loc.latitude >= 46.0 && loc.latitude <= 55.5
        && loc.longitude >= 5.0 && loc.longitude <= 16.5;
}

inline bool isEumetsatDisk(const LocationInfo &loc)
{
    return loc.latitude >= -55.0 && loc.latitude <= 72.0
        && loc.longitude >= -55.0 && loc.longitude <= 55.0;
}

inline bool isEuropeDwd(const LocationInfo &loc)
{
    return loc.latitude >= 36.0 && loc.latitude <= 68.0
        && loc.longitude >= -12.0 && loc.longitude <= 32.0;
}

inline bool isEuropePollen(const LocationInfo &loc)
{
    return loc.latitude >= 28.0 && loc.latitude <= 72.0
        && loc.longitude >= -15.0 && loc.longitude <= 45.0;
}

} // namespace GeoRegion

struct FrameSeriesSpec {
    QString urlTemplate;       // Uses %1 for formatted UTC timestamp
    QString timestampFormat;   // e.g. "yyyy-MM-dd'T'HH:mm:00.000'Z'"
    int latencySeconds = 0;
    int stepSeconds = 600;
    int frameCount = 8;
    int maxNativeZoom = 7;
    QString sourceId;
};

class MapLayerCatalog {
public:
    static QVector<RadarFrame> buildTimeSeriesFrames(const FrameSeriesSpec &spec, const QDateTime &nowUtc);
    static void appendOpticalFlowForecastFrames(QVector<RadarFrame> &frames, int stepMinutes = 10, int count = 6);
    static void appendBlendedForecastFrames(QVector<RadarFrame> &frames,
                                            const QString &nwpWmsLayer = QStringLiteral("GDPS_15km_PrecipRate"),
                                            int nwpMaxNativeZoom = 6);

    static QVector<RadarFrame> parseRainViewerManifest(const QByteArray &data,
                                                       QString *errorOut = nullptr,
                                                       bool includeFuture = false);
    static QVector<RadarFrame> buildIemNexradFrames(const QDateTime &nowUtc, bool includeFuture = false);
    static QVector<RadarFrame> buildFmiFinlandFrames(const QDateTime &nowUtc, bool includeFuture = false);
    static QVector<RadarFrame> buildEumetsatRainFrames(const QDateTime &nowUtc, bool includeFuture = false);
    static QVector<RadarFrame> buildEumetsatLightningFrames(const QDateTime &nowUtc);
    static QVector<RadarFrame> buildEumetsatIrSatelliteFrames(const QDateTime &nowUtc);
    static QVector<RadarFrame> buildEumetsatDustRgbFrames(const QDateTime &nowUtc);
    static QVector<RadarFrame> buildNasaAodDustFrames(const QDateTime &nowUtc);
    static QVector<RadarFrame> buildEumetsatStormCellsFrames(const QDateTime &nowUtc);
    static QVector<RadarFrame> buildEumetsatWildfiresFrames(const QDateTime &nowUtc);
    static QVector<RadarFrame> buildGoesSatelliteFrames(const QDateTime &nowUtc, bool west);
    static QVector<RadarFrame> buildHimawariSatelliteFrames(const QDateTime &nowUtc);
    static QVector<RadarFrame> buildNoaaUsWarningsFrames(const QDateTime &nowUtc);
    static QVector<RadarFrame> buildWaqiAirQualityFrames(const QDateTime &nowUtc);
    static QVector<RadarFrame> buildDwdEuropeFrames(const QDateTime &nowUtc, bool includeFuture = false);
    static QVector<RadarFrame> buildGeoMetCanadaFrames(const QDateTime &nowUtc, bool includeFuture = false);
    static QVector<RadarFrame> buildGeoMetGdpsFrames(const QString &wmsLayer,
                                                     const QDateTime &nowUtc,
                                                     const QStringList &extraWmsLayers = {});
    static QVector<RadarFrame> buildOwmLayerFrames(const QString &layer,
                                                   const QString &apiKey,
                                                   const QDateTime &nowUtc);

    static QString detectBestFreeSource(const LocationInfo &location);
    static QString fallbackRadarSource(const LocationInfo &location, const QString &currentSource, bool hasOwmKey);
    static QString sourceDisplayName(const QString &sourceId);
    static QVariantList radarSourceOptions(const QString &autoLabel);

    static QVariantList availableMapLayers(const LocationInfo &location);
    static QVariantList overlayFramesForLayer(const QString &layerId,
                                              const LocationInfo &location,
                                              bool useOwm,
                                              const QString &owmKey);
    static QString overlayAttributionForLayer(const QString &layerId,
                                              const LocationInfo &location,
                                              bool useOwm);
    static QString openActionLabelForLayer(const QString &layerId);
    static QVariantMap legendSpecForLayer(const QString &layerId,
                                          const QString &radarSource,
                                          const LocationInfo &location,
                                          bool imperial);

    static QString basemapUrlTemplate(const QString &mapTheme, bool isDarkUi);
    static QString basemapOverlayUrlTemplate(const QString &mapTheme, bool isDarkUi);
    static QString basemapAttribution(const QString &mapTheme);
};

} // namespace PlasmaCast
