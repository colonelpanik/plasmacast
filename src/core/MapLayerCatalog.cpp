#include "MapLayerCatalog.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimeZone>

namespace PlasmaCast {

namespace {

QString eumetsatWmsTemplate(const QString &layerName)
{
    return QStringLiteral(
               "https://view.eumetsat.int/geoserver/wms?service=WMS&version=1.1.1"
               "&request=GetMap&layers=%1&styles=&srs=EPSG:3857"
               "&bbox={bbox3857}&width=256&height=256&format=image/png"
               "&transparent=true&time=%2")
        .arg(layerName, QStringLiteral("%1"));
}

QVariantList makeStops(std::initializer_list<std::pair<double, const char *>> pairs)
{
    QVariantList out;
    out.reserve(static_cast<int>(pairs.size()));
    for (const auto &[pos, color] : pairs) {
        out.append(QVariantMap{
            {QStringLiteral("pos"), pos},
            {QStringLiteral("color"), QLatin1String(color)},
        });
    }
    return out;
}

QVariantList makeStrings(std::initializer_list<const char *> items)
{
    QVariantList out;
    out.reserve(static_cast<int>(items.size()));
    for (const char *s : items) {
        out.append(QString::fromUtf8(s));
    }
    return out;
}

QVariantList makeSwatches(std::initializer_list<const char *> colors)
{
    QVariantList out;
    out.reserve(static_cast<int>(colors.size()));
    for (const char *c : colors) {
        out.append(QLatin1String(c));
    }
    return out;
}

} // namespace

QVector<RadarFrame> MapLayerCatalog::buildTimeSeriesFrames(const FrameSeriesSpec &spec, const QDateTime &nowUtc)
{
    const qint64 secs = nowUtc.toSecsSinceEpoch() - spec.latencySeconds;
    const qint64 aligned = (secs / spec.stepSeconds) * spec.stepSeconds;
    const QDateTime latestUtc = QDateTime::fromSecsSinceEpoch(aligned, QTimeZone::utc());

    QVector<RadarFrame> frames;
    frames.reserve(spec.frameCount);
    for (int i = spec.frameCount - 1; i >= 0; --i) {
        const QDateTime ts = latestUtc.addSecs(-static_cast<qint64>(i) * spec.stepSeconds);
        RadarFrame f;
        f.timestampUtc = ts;
        f.label = ts.toLocalTime().toString(QStringLiteral("HH:mm"));
        const QString iso = ts.toString(spec.timestampFormat);
        f.tileUrlTemplate = spec.urlTemplate.arg(iso);
        f.maxNativeZoom = spec.maxNativeZoom;
        f.source = spec.sourceId;
        frames.append(f);
    }
    return frames;
}

void MapLayerCatalog::appendOpticalFlowForecastFrames(QVector<RadarFrame> &frames, int stepMinutes, int count)
{
    if (frames.size() < 2 || stepMinutes <= 0 || count <= 0) {
        return;
    }
    const RadarFrame latest = frames.last();
    for (int i = 1; i <= count; ++i) {
        const int mins = i * stepMinutes;
        const QDateTime ts = latest.timestampUtc.addSecs(mins * 60);
        RadarFrame f;
        f.timestampUtc = ts;
        f.label = QStringLiteral("+%1m (%2)").arg(mins).arg(ts.toLocalTime().toString(QStringLiteral("HH:mm")));
        f.tileUrlTemplate = latest.tileUrlTemplate;
        f.maxNativeZoom = latest.maxNativeZoom;
        f.source = latest.source;
        f.isForecast = true;
        f.forecastKind = QStringLiteral("advect");
        f.forecastOffsetMinutes = mins;
        frames.append(f);
    }
}

void MapLayerCatalog::appendBlendedForecastFrames(QVector<RadarFrame> &frames,
                                                  const QString &nwpWmsLayer,
                                                  int nwpMaxNativeZoom)
{
    if (frames.size() < 2) {
        return;
    }
    const RadarFrame latest = frames.last();
    static const QVector<int> leadMinutes = {10, 20, 30, 45, 60, 75, 90, 105, 120};
    auto makeGeoMetUrl = [&nwpWmsLayer](const QDateTime &hourUtc) {
        const QString iso = hourUtc.toString(QStringLiteral("yyyy-MM-dd'T'HH:00:00'Z'"));
        return QStringLiteral(
                   "https://geo.weather.gc.ca/geomet?SERVICE=WMS&VERSION=1.3.0"
                   "&REQUEST=GetMap&LAYERS=%1&STYLES=&CRS=EPSG:3857"
                   "&BBOX={bbox3857}&WIDTH=256&HEIGHT=256&FORMAT=image/png"
                   "&TRANSPARENT=TRUE&TIME=%2")
            .arg(nwpWmsLayer, iso);
    };

    for (int mins : leadMinutes) {
        const QDateTime ts = latest.timestampUtc.addSecs(mins * 60);
        const qint64 secs = ts.toSecsSinceEpoch();
        const qint64 h0Secs = (secs / 3600) * 3600;
        const QDateTime h0Utc = QDateTime::fromSecsSinceEpoch(h0Secs, QTimeZone::utc());
        const QDateTime h1Utc = h0Utc.addSecs(3600);
        const double hourFrac = static_cast<double>(secs - h0Secs) / 3600.0;

        RadarFrame f;
        f.timestampUtc = ts;
        f.label = QStringLiteral("+%1m (%2)").arg(mins).arg(ts.toLocalTime().toString(QStringLiteral("HH:mm")));
        f.tileUrlTemplate = latest.tileUrlTemplate;
        f.nwpTileUrlTemplate = makeGeoMetUrl(h0Utc);
        f.nwpNextTileUrlTemplate = makeGeoMetUrl(h1Utc);
        f.nwpHourFraction = hourFrac;
        f.nwpMaxNativeZoom = nwpMaxNativeZoom;
        f.maxNativeZoom = latest.maxNativeZoom;
        f.source = latest.source;
        f.isForecast = true;
        f.forecastKind = QStringLiteral("blend");
        f.forecastOffsetMinutes = mins;
        frames.append(f);
    }
}

QVector<RadarFrame> MapLayerCatalog::parseRainViewerManifest(const QByteArray &data,
                                                             QString *errorOut,
                                                             bool includeFuture)
{
    QVector<RadarFrame> result;
    QJsonParseError jsonErr;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &jsonErr);
    if (jsonErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid RainViewer manifest: %1").arg(jsonErr.errorString());
        }
        return result;
    }

    const QJsonObject root = doc.object();
    const QString host = root.value(QStringLiteral("host"))
                             .toString(QStringLiteral("https://tilecache.rainviewer.com"));
    const QJsonArray pastArr = root.value(QStringLiteral("radar")).toObject().value(QStringLiteral("past")).toArray();

    for (const QJsonValue &val : pastArr) {
        const QJsonObject item = val.toObject();
        const qint64 ts = item.value(QStringLiteral("time")).toInteger();
        const QString path = item.value(QStringLiteral("path")).toString();
        if (ts <= 0 || path.isEmpty()) {
            continue;
        }

        RadarFrame frame;
        frame.timestampUtc = QDateTime::fromSecsSinceEpoch(ts, QTimeZone::utc());
        frame.label = frame.timestampUtc.toLocalTime().toString(QStringLiteral("HH:mm"));
        // RainViewer free tier: Universal Blue (scheme 2), smooth=1, snow=1, max native zoom=7
        frame.tileUrlTemplate = QStringLiteral("%1%2/256/{z}/{x}/{y}/2/1_1.png").arg(host, path);
        frame.maxNativeZoom = 7;
        frame.source = QStringLiteral("rainviewer");
        result.append(frame);
    }

    if (result.size() > 6) {
        result = result.mid(result.size() - 6);
    }

    if (result.isEmpty() && errorOut) {
        *errorOut = QStringLiteral("No radar frames returned by RainViewer.");
    } else if (includeFuture && result.size() >= 2) {
        appendBlendedForecastFrames(result, QStringLiteral("GDPS_15km_PrecipRate"), 6);
    }
    return result;
}

QVector<RadarFrame> MapLayerCatalog::buildIemNexradFrames(const QDateTime &nowUtc, bool includeFuture)
{
    QVector<RadarFrame> frames;
    const qint64 alignedSecs = (nowUtc.toSecsSinceEpoch() / 300) * 300;
    const QDateTime baseUtc = QDateTime::fromSecsSinceEpoch(alignedSecs, QTimeZone::utc());

    static const QVector<int> offsets = {50, 45, 40, 35, 30, 25, 20, 15, 10, 5, 0};
    frames.reserve(offsets.size() + (includeFuture ? 8 : 0));

    for (int minsAgo : offsets) {
        RadarFrame f;
        f.timestampUtc = baseUtc.addSecs(-minsAgo * 60);
        f.label = f.timestampUtc.toLocalTime().toString(QStringLiteral("HH:mm"));
        const QString suffix = (minsAgo == 0)
            ? QString()
            : QStringLiteral("-m%1m").arg(minsAgo, 2, 10, QLatin1Char('0'));
        f.tileUrlTemplate = QStringLiteral(
                                "https://mesonet.agron.iastate.edu/cache/tile.py/1.0.0/"
                                "nexrad-n0q-900913%1/{z}/{x}/{y}.png")
                                .arg(suffix);
        f.maxNativeZoom = 9;
        f.source = QStringLiteral("nexrad");
        frames.append(f);
    }

    if (includeFuture) {
        static const QVector<int> futureMins = {15, 30, 45, 60, 75, 90, 105, 120};
        for (int minsAhead : futureMins) {
            const QDateTime ts = baseUtc.addSecs(minsAhead * 60);
            RadarFrame f;
            f.timestampUtc = ts;
            f.label = QStringLiteral("+%1m (%2)").arg(minsAhead).arg(ts.toLocalTime().toString(QStringLiteral("HH:mm")));
            f.tileUrlTemplate = QStringLiteral(
                                    "https://mesonet.agron.iastate.edu/cache/tile.py/1.0.0/"
                                    "hrrr::REFD-F%1-0/{z}/{x}/{y}.png")
                                    .arg(minsAhead, 4, 10, QLatin1Char('0'));
            f.maxNativeZoom = 8;
            f.source = QStringLiteral("nexrad");
            f.isForecast = true;
            f.forecastKind = QStringLiteral("model");
            f.forecastOffsetMinutes = minsAhead;
            frames.append(f);
        }
    }
    return frames;
}

QVector<RadarFrame> MapLayerCatalog::buildFmiFinlandFrames(const QDateTime &nowUtc, bool includeFuture)
{
    auto frames = buildTimeSeriesFrames(
        {QStringLiteral("https://openwms.fmi.fi/geoserver/Radar/wms?service=WMS&version=1.1.1"
                        "&request=GetMap&layers=Radar:suomi_dbz_eureffin&styles=&srs=EPSG:3857"
                        "&bbox={bbox3857}&width=256&height=256&format=image/png"
                        "&transparent=true&time=%1"),
         QStringLiteral("yyyy-MM-dd'T'HH:mm:00.000'Z'"),
         10 * 60,
         300,
         10,
         9,
         QStringLiteral("fmi_fi")},
        nowUtc);
    if (includeFuture) {
        appendBlendedForecastFrames(frames, QStringLiteral("GDPS_15km_PrecipRate"), 6);
    }
    return frames;
}

QVector<RadarFrame> MapLayerCatalog::buildEumetsatRainFrames(const QDateTime &nowUtc, bool includeFuture)
{
    auto frames = buildTimeSeriesFrames(
        {eumetsatWmsTemplate(QStringLiteral("mtg_fd:h40b")),
         QStringLiteral("yyyy-MM-dd'T'HH:mm:00.000'Z'"),
         30 * 60,
         600,
         9,
         7,
         QStringLiteral("eumetsat_rain")},
        nowUtc);
    if (includeFuture) {
        appendBlendedForecastFrames(frames, QStringLiteral("GDPS_15km_PrecipRate"), 6);
    }
    return frames;
}

QVector<RadarFrame> MapLayerCatalog::buildEumetsatLightningFrames(const QDateTime &nowUtc)
{
    return buildTimeSeriesFrames(
        {eumetsatWmsTemplate(QStringLiteral("mtg_fd:li_afa")),
         QStringLiteral("yyyy-MM-dd'T'HH:mm:00.000'Z'"),
         15 * 60,
         300,
         10,
         7,
         QStringLiteral("eumetsat_lightning")},
        nowUtc);
}

QVector<RadarFrame> MapLayerCatalog::buildEumetsatIrSatelliteFrames(const QDateTime &nowUtc)
{
    return buildTimeSeriesFrames(
        {eumetsatWmsTemplate(QStringLiteral("mtg_fd:ir105_hrfi")),
         QStringLiteral("yyyy-MM-dd'T'HH:mm:00.000'Z'"),
         20 * 60,
         600,
         8,
         8,
         QStringLiteral("eumetsat_ir")},
        nowUtc);
}

QVector<RadarFrame> MapLayerCatalog::buildEumetsatDustRgbFrames(const QDateTime &nowUtc)
{
    return buildTimeSeriesFrames(
        {eumetsatWmsTemplate(QStringLiteral("mtg_fd:rgb_dust")),
         QStringLiteral("yyyy-MM-dd'T'HH:mm:00.000'Z'"),
         25 * 60,
         600,
         8,
         7,
         QStringLiteral("eumetsat_dust")},
        nowUtc);
}

QVector<RadarFrame> MapLayerCatalog::buildNasaAodDustFrames(const QDateTime &nowUtc)
{
    RadarFrame f;
    f.timestampUtc = nowUtc;
    f.label = QStringLiteral("Latest Pass");
    f.tileUrlTemplate = QStringLiteral(
        "https://gibs.earthdata.nasa.gov/wmts/epsg3857/best/"
        "MODIS_Combined_Value_Added_AOD/default/default/"
        "GoogleMapsCompatible_Level6/{z}/{y}/{x}.png");
    f.maxNativeZoom = 6;
    f.source = QStringLiteral("nasa_aod");
    return {f};
}

QVector<RadarFrame> MapLayerCatalog::buildEumetsatStormCellsFrames(const QDateTime &nowUtc)
{
    return buildTimeSeriesFrames(
        {eumetsatWmsTemplate(QStringLiteral("msg_fes:rdt")),
         QStringLiteral("yyyy-MM-dd'T'HH:mm:00.000'Z'"),
         25 * 60,
         900,
         8,
         7,
         QStringLiteral("eumetsat_storms")},
        nowUtc);
}

QVector<RadarFrame> MapLayerCatalog::buildEumetsatWildfiresFrames(const QDateTime &nowUtc)
{
    return buildTimeSeriesFrames(
        {eumetsatWmsTemplate(QStringLiteral("mtg_fd:frp")),
         QStringLiteral("yyyy-MM-dd'T'HH:mm:00.000'Z'"),
         25 * 60,
         600,
         6,
         7,
         QStringLiteral("eumetsat_fires")},
        nowUtc);
}

QVector<RadarFrame> MapLayerCatalog::buildGoesSatelliteFrames(const QDateTime &nowUtc, bool west)
{
    const QString layer = west ? QStringLiteral("GOES-West_ABI_Band13_Clean_Infrared")
                               : QStringLiteral("GOES-East_ABI_Band13_Clean_Infrared");
    const QString tpl = QStringLiteral(
                            "https://gibs.earthdata.nasa.gov/wmts/epsg3857/best/%1"
                            "/default/%2/GoogleMapsCompatible_Level6/{z}/{y}/{x}.png")
                            .arg(layer, QStringLiteral("%1"));
    return buildTimeSeriesFrames(
        {tpl,
         QStringLiteral("yyyy-MM-dd'T'HH:mm:00'Z'"),
         45 * 60,
         1800,
         7,
         6,
         west ? QStringLiteral("goes_west") : QStringLiteral("goes_east")},
        nowUtc);
}

QVector<RadarFrame> MapLayerCatalog::buildHimawariSatelliteFrames(const QDateTime &nowUtc)
{
    return buildTimeSeriesFrames(
        {QStringLiteral("https://gibs.earthdata.nasa.gov/wmts/epsg3857/best/"
                        "Himawari_AHI_Band13_Clean_Infrared/default/%1/"
                        "GoogleMapsCompatible_Level6/{z}/{y}/{x}.png"),
         QStringLiteral("yyyy-MM-dd'T'HH:mm:00'Z'"),
         45 * 60,
         1800,
         7,
         6,
         QStringLiteral("himawari")},
        nowUtc);
}

QVector<RadarFrame> MapLayerCatalog::buildNoaaUsWarningsFrames(const QDateTime &nowUtc)
{
    RadarFrame f;
    f.timestampUtc = nowUtc;
    f.label = QStringLiteral("Live (%1)").arg(nowUtc.toLocalTime().toString(QStringLiteral("HH:mm")));
    f.tileUrlTemplate = QStringLiteral(
        "https://mapservices.weather.noaa.gov/eventdriven/rest/services/WWA/"
        "watch_warn_adv/MapServer/export?bbox={bbox3857}&bboxSR=3857&imageSR=3857"
        "&size=256,256&format=png32&transparent=true&f=image");
    f.maxNativeZoom = 8;
    f.source = QStringLiteral("noaa_wwa");
    return {f};
}

QVector<RadarFrame> MapLayerCatalog::buildWaqiAirQualityFrames(const QDateTime &nowUtc)
{
    RadarFrame f;
    f.timestampUtc = nowUtc;
    f.label = QStringLiteral("Live (%1)").arg(nowUtc.toLocalTime().toString(QStringLiteral("HH:mm")));
    f.tileUrlTemplate = QStringLiteral("https://tiles.aqicn.org/tiles/usepa-aqi/{z}/{x}/{y}.png");
    f.maxNativeZoom = 11;
    f.source = QStringLiteral("waqi");
    return {f};
}

QVector<RadarFrame> MapLayerCatalog::buildDwdEuropeFrames(const QDateTime &nowUtc, bool includeFuture)
{
    auto frames = buildTimeSeriesFrames(
        {QStringLiteral("https://maps.dwd.de/geoserver/dwd/wms?service=WMS&version=1.1.1"
                        "&request=GetMap&layers=dwd:Niederschlagsradar&styles=&srs=EPSG:3857"
                        "&bbox={bbox3857}&width=256&height=256&format=image/png"
                        "&transparent=true&time=%1"),
         QStringLiteral("yyyy-MM-dd'T'HH:mm:00.000'Z'"),
         10 * 60,
         300,
         8,
         9,
         QStringLiteral("dwd_eu")},
        nowUtc);

    if (includeFuture && !frames.isEmpty()) {
        const QDateTime latestUtc = frames.last().timestampUtc;
        static const QVector<int> futureMins = {15, 30, 45, 60, 75, 90, 105, 120};
        for (int minsAhead : futureMins) {
            const QDateTime ts = latestUtc.addSecs(minsAhead * 60);
            const QString iso = ts.toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:00.000'Z'"));
            RadarFrame f;
            f.timestampUtc = ts;
            f.label = QStringLiteral("+%1m (%2)").arg(minsAhead).arg(ts.toLocalTime().toString(QStringLiteral("HH:mm")));
            f.tileUrlTemplate = QStringLiteral(
                                    "https://maps.dwd.de/geoserver/dwd/wms?service=WMS&version=1.1.1"
                                    "&request=GetMap&layers=dwd:Radar_rv_product_1x1km_ger&styles=&srs=EPSG:3857"
                                    "&bbox={bbox3857}&width=256&height=256&format=image/png"
                                    "&transparent=true&time=%1")
                                    .arg(iso);
            f.maxNativeZoom = 9;
            f.source = QStringLiteral("dwd_eu");
            f.isForecast = true;
            f.forecastKind = QStringLiteral("model");
            f.forecastOffsetMinutes = minsAhead;
            frames.append(f);
        }
    }
    return frames;
}

QVector<RadarFrame> MapLayerCatalog::buildGeoMetCanadaFrames(const QDateTime &nowUtc, bool includeFuture)
{
    auto frames = buildTimeSeriesFrames(
        {QStringLiteral("https://geo.weather.gc.ca/geomet?SERVICE=WMS&VERSION=1.3.0"
                        "&REQUEST=GetMap&LAYERS=RADAR_1KM_RRAI&STYLES=&CRS=EPSG:3857"
                        "&BBOX={bbox3857}&WIDTH=256&HEIGHT=256&FORMAT=image/png"
                        "&TRANSPARENT=TRUE&TIME=%1"),
         QStringLiteral("yyyy-MM-dd'T'HH:mm:00'Z'"),
         12 * 60,
         360,
         8,
         9,
         QStringLiteral("geomet_ca")},
        nowUtc);
    if (includeFuture) {
        appendBlendedForecastFrames(frames, QStringLiteral("HRDPS.CONTINENTAL_RT"), 8);
    }
    return frames;
}

QVector<RadarFrame> MapLayerCatalog::buildGeoMetGdpsFrames(const QString &wmsLayer,
                                                           const QDateTime &nowUtc,
                                                           const QStringList &extraWmsLayers)
{
    const qint64 aligned = (nowUtc.toSecsSinceEpoch() / 3600) * 3600;
    const QDateTime startUtc = QDateTime::fromSecsSinceEpoch(aligned, QTimeZone::utc());
    const bool useSingleImageWms = !extraWmsLayers.isEmpty();

    auto makeUrl = [useSingleImageWms](const QString &layer, const QString &iso) {
        return QStringLiteral(
                   "https://geo.weather.gc.ca/geomet?SERVICE=WMS&VERSION=1.3.0"
                   "&REQUEST=GetMap&LAYERS=%1&STYLES=&CRS=EPSG:3857"
                   "&BBOX={bbox3857}&WIDTH=%3&HEIGHT=%4&FORMAT=image/png"
                   "&TRANSPARENT=TRUE&TIME=%2")
            .arg(layer,
                 iso,
                 useSingleImageWms ? QStringLiteral("{width}") : QStringLiteral("256"),
                 useSingleImageWms ? QStringLiteral("{height}") : QStringLiteral("256"));
    };

    QVector<RadarFrame> frames;
    frames.reserve(24);
    for (int h = 0; h < 24; ++h) {
        const QDateTime ts = startUtc.addSecs(h * 3600);
        const QString iso = ts.toString(QStringLiteral("yyyy-MM-dd'T'HH:00:00'Z'"));
        const QString localHhmm = ts.toLocalTime().toString(QStringLiteral("HH:mm"));

        RadarFrame f;
        f.timestampUtc = ts;
        f.label = (h == 0)
            ? QStringLiteral("Now (%1)").arg(localHhmm)
            : QStringLiteral("+%1h (%2)").arg(h).arg(localHhmm);
        f.tileUrlTemplate = makeUrl(wmsLayer, iso);
        for (const QString &extra : extraWmsLayers) {
            if (!extra.isEmpty()) {
                f.extraTileUrlTemplates.append(makeUrl(extra, iso));
            }
        }
        f.maxNativeZoom = extraWmsLayers.isEmpty() ? 6 : 7;
        f.source = QStringLiteral("geomet_gdps");
        frames.append(f);
    }
    return frames;
}

QVector<RadarFrame> MapLayerCatalog::buildOwmLayerFrames(const QString &layer,
                                                         const QString &apiKey,
                                                         const QDateTime &nowUtc)
{
    RadarFrame f;
    f.timestampUtc = nowUtc;
    f.label = QStringLiteral("Live (%1)").arg(nowUtc.toLocalTime().toString(QStringLiteral("HH:mm")));
    f.tileUrlTemplate = QStringLiteral("https://tile.openweathermap.org/map/%1/{z}/{x}/{y}.png?appid=%2")
                            .arg(layer, apiKey);
    f.maxNativeZoom = 14;
    f.source = QStringLiteral("owm");
    return {f};
}

QString MapLayerCatalog::detectBestFreeSource(const LocationInfo &location)
{
    if (GeoRegion::isUs(location)) {
        return QStringLiteral("nexrad");
    }
    if (GeoRegion::isCanada(location)) {
        return QStringLiteral("geomet_ca");
    }
    if (GeoRegion::isFinland(location)) {
        return QStringLiteral("fmi_fi");
    }
    if (GeoRegion::isDwdCore(location)) {
        return QStringLiteral("dwd_eu");
    }
    if (GeoRegion::isEumetsatDisk(location)) {
        return QStringLiteral("eumetsat_rain");
    }
    return QStringLiteral("rainviewer");
}

QString MapLayerCatalog::fallbackRadarSource(const LocationInfo &location,
                                             const QString &currentSource,
                                             bool hasOwmKey)
{
    if (GeoRegion::isUs(location)) {
        if (currentSource != QStringLiteral("nexrad")) {
            return QStringLiteral("nexrad");
        }
        return hasOwmKey ? QStringLiteral("owm") : QStringLiteral("rainviewer");
    }
    if (GeoRegion::isCanada(location)) {
        if (currentSource != QStringLiteral("geomet_ca")) {
            return QStringLiteral("geomet_ca");
        }
        return QStringLiteral("nexrad");
    }
    if (GeoRegion::isFinland(location)) {
        if (currentSource != QStringLiteral("fmi_fi")) {
            return QStringLiteral("fmi_fi");
        }
        return QStringLiteral("eumetsat_rain");
    }
    if (GeoRegion::isEuropeDwd(location)) {
        if (currentSource != QStringLiteral("dwd_eu")) {
            return QStringLiteral("dwd_eu");
        }
        return QStringLiteral("eumetsat_rain");
    }
    if (GeoRegion::isEumetsatDisk(location)) {
        if (currentSource != QStringLiteral("eumetsat_rain")) {
            return QStringLiteral("eumetsat_rain");
        }
        return hasOwmKey ? QStringLiteral("owm") : QStringLiteral("rainviewer");
    }
    if (hasOwmKey && currentSource != QStringLiteral("owm")) {
        return QStringLiteral("owm");
    }
    return {};
}

QString MapLayerCatalog::sourceDisplayName(const QString &sourceId)
{
    if (sourceId == QStringLiteral("fmi_fi")) {
        return QStringLiteral("FMI Finland 1km Radar");
    }
    if (sourceId == QStringLiteral("eumetsat_rain")) {
        return QStringLiteral("EUMETSAT Europe/Africa Rain");
    }
    if (sourceId == QStringLiteral("eumetsat_lightning")) {
        return QStringLiteral("EUMETSAT Live Lightning");
    }
    if (sourceId == QStringLiteral("dwd_eu")) {
        return QStringLiteral("DWD Europe Radar");
    }
    if (sourceId == QStringLiteral("nexrad")) {
        return QStringLiteral("IEM NEXRAD (US HD)");
    }
    if (sourceId == QStringLiteral("geomet_ca")) {
        return QStringLiteral("MSC GeoMet (Canada 1km)");
    }
    if (sourceId == QStringLiteral("owm")) {
        return QStringLiteral("OpenWeatherMap (API Key)");
    }
    if (sourceId == QStringLiteral("rainviewer")) {
        return QStringLiteral("RainViewer (Global)");
    }
    return QStringLiteral("Auto");
}

QVariantList MapLayerCatalog::radarSourceOptions(const QString &autoLabel)
{
    auto opt = [](const QString &id, const QString &label) {
        return QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("label"), label}};
    };
    return {
        opt(QStringLiteral("auto"), autoLabel.isEmpty() ? QStringLiteral("Auto (Best for City)") : autoLabel),
        opt(QStringLiteral("fmi_fi"), QStringLiteral("FMI Finland 1km Radar (Free)")),
        opt(QStringLiteral("eumetsat_rain"), QStringLiteral("EUMETSAT Europe/Africa Rain (Free)")),
        opt(QStringLiteral("dwd_eu"), QStringLiteral("DWD Europe Radar (Free)")),
        opt(QStringLiteral("nexrad"), QStringLiteral("IEM NEXRAD (US HD, Free)")),
        opt(QStringLiteral("geomet_ca"), QStringLiteral("MSC GeoMet (Canada 1km, Free)")),
        opt(QStringLiteral("rainviewer"), QStringLiteral("RainViewer (Global, Free)")),
        opt(QStringLiteral("owm"), QStringLiteral("OpenWeatherMap (API Key)")),
    };
}

QVariantList MapLayerCatalog::availableMapLayers(const LocationInfo &location)
{
    auto makeLayer = [](const QString &id,
                        const QString &label,
                        const QString &icon,
                        const QString &kind,
                        bool requiresWeb) {
        QString slug = id;
        slug.replace(QLatin1Char('_'), QLatin1Char('-'));
        return QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("label"), label},
            {QStringLiteral("icon"), icon},
            {QStringLiteral("iconSource"), QStringLiteral("qrc:/plasmacast/icons/layer-%1.svg").arg(slug)},
            {QStringLiteral("kind"), kind},
            {QStringLiteral("requiresWeb"), requiresWeb},
        };
    };

    QVariantList layers;
    layers.append(makeLayer(QStringLiteral("radar"), QStringLiteral("Radar"), QStringLiteral("weather-showers"), QStringLiteral("radar"), false));
    layers.append(makeLayer(QStringLiteral("satellite"), QStringLiteral("IR Satellite"), QStringLiteral("weather-many-clouds"), QStringLiteral("overlay"), true));

    if (GeoRegion::isEumetsatDisk(location)) {
        layers.append(makeLayer(QStringLiteral("lightning"), QStringLiteral("Lightning"), QStringLiteral("weather-storm"), QStringLiteral("overlay"), true));
        layers.append(makeLayer(QStringLiteral("storms"), QStringLiteral("Storm Cells"), QStringLiteral("weather-storm-day"), QStringLiteral("overlay"), true));
    }

    if (GeoRegion::isUs(location)) {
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

    if (GeoRegion::isEuropePollen(location)) {
        layers.append(makeLayer(QStringLiteral("pollen"), QStringLiteral("Pollen"), QStringLiteral("weather-clear"), QStringLiteral("aqGrid"), true));
    }

    if (GeoRegion::isEumetsatDisk(location)) {
        layers.append(makeLayer(QStringLiteral("fires"), QStringLiteral("Wildfires"), QStringLiteral("dialog-warning"), QStringLiteral("overlay"), true));
    }

    return layers;
}

QVariantList MapLayerCatalog::overlayFramesForLayer(const QString &layerId,
                                                    const LocationInfo &location,
                                                    bool useOwm,
                                                    const QString &owmKey)
{
    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    QVector<RadarFrame> frames;

    if (layerId == QStringLiteral("lightning")) {
        frames = buildEumetsatLightningFrames(nowUtc);
    } else if (layerId == QStringLiteral("storms")) {
        frames = buildEumetsatStormCellsFrames(nowUtc);
    } else if (layerId == QStringLiteral("fires")) {
        frames = buildEumetsatWildfiresFrames(nowUtc);
    } else if (layerId == QStringLiteral("us_alerts")) {
        frames = buildNoaaUsWarningsFrames(nowUtc);
    } else if (layerId == QStringLiteral("aqi")) {
        frames = buildWaqiAirQualityFrames(nowUtc);
    } else if (layerId == QStringLiteral("dust")) {
        frames = GeoRegion::isEumetsatDisk(location)
            ? buildEumetsatDustRgbFrames(nowUtc)
            : buildNasaAodDustFrames(nowUtc);
    } else if (layerId == QStringLiteral("snow")) {
        frames = buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_Snow-Accum1h"), nowUtc);
    } else if (layerId == QStringLiteral("precip")) {
        frames = useOwm
            ? buildOwmLayerFrames(QStringLiteral("precipitation_new"), owmKey, nowUtc)
            : buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_PrecipRate"), nowUtc);
    } else if (layerId == QStringLiteral("pressure")) {
        frames = useOwm
            ? buildOwmLayerFrames(QStringLiteral("pressure_new"), owmKey, nowUtc)
            : buildGeoMetGdpsFrames(
                  QStringLiteral("GDPS_15km_Pressure_MSL"),
                  nowUtc,
                  {QStringLiteral("GDPS_15km_Pressure_MSL-Contour"), QStringLiteral("GDPS_15km_HighLowPressure_MSL")});
    } else if (layerId == QStringLiteral("humidity")) {
        frames = buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_RelativeHumidity_2m"), nowUtc);
    } else if (layerId == QStringLiteral("temp")) {
        frames = useOwm
            ? buildOwmLayerFrames(QStringLiteral("temp_new"), owmKey, nowUtc)
            : buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_AirTemp_2m"), nowUtc);
    } else if (layerId == QStringLiteral("clouds")) {
        frames = useOwm
            ? buildOwmLayerFrames(QStringLiteral("clouds_new"), owmKey, nowUtc)
            : buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_TotalCloudCover"), nowUtc);
    } else if (layerId == QStringLiteral("gusts")) {
        frames = buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_WindGust_10m"), nowUtc);
    } else if (layerId == QStringLiteral("uv")) {
        frames = buildGeoMetGdpsFrames(QStringLiteral("GDPS_15km_UVIndex"), nowUtc);
    } else if (layerId == QStringLiteral("satellite")) {
        const double lon = location.longitude;
        if (lon >= -55.0 && lon <= 55.0) {
            frames = buildEumetsatIrSatelliteFrames(nowUtc);
        } else if (lon > 55.0) {
            frames = buildHimawariSatelliteFrames(nowUtc);
        } else if (lon >= -110.0) {
            frames = buildGoesSatelliteFrames(nowUtc, false);
        } else {
            frames = buildGoesSatelliteFrames(nowUtc, true);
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

QString MapLayerCatalog::overlayAttributionForLayer(const QString &layerId,
                                                    const LocationInfo &location,
                                                    bool useOwm)
{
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
        return GeoRegion::isEumetsatDisk(location)
            ? QStringLiteral("Dust RGB Satellite: EUMETSAT Meteosat MTG (Magenta = Dust, Red-Brown = High Cloud, Green = Cirrus)")
            : QStringLiteral("Dust & Aerosol Optical Depth: NASA GIBS MODIS (Global)");
    }
    if (layerId == QStringLiteral("satellite")) {
        const double lon = location.longitude;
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

QString MapLayerCatalog::openActionLabelForLayer(const QString &layerId)
{
    static const QHash<QString, QString> labels = {
        {QStringLiteral("satellite"), QStringLiteral("Open IR Satellite →")},
        {QStringLiteral("clouds"), QStringLiteral("Open Cloud Cover →")},
        {QStringLiteral("precip"), QStringLiteral("Open Rain Forecast →")},
        {QStringLiteral("snow"), QStringLiteral("Open Snowfall Map →")},
        {QStringLiteral("temp"), QStringLiteral("Open Temperature Map →")},
        {QStringLiteral("pressure"), QStringLiteral("Open Pressure & Isobars →")},
        {QStringLiteral("humidity"), QStringLiteral("Open Humidity Map →")},
        {QStringLiteral("wind"), QStringLiteral("Open Wind Map →")},
        {QStringLiteral("gusts"), QStringLiteral("Open Wind Gusts →")},
        {QStringLiteral("uv"), QStringLiteral("Open UV Index Map →")},
        {QStringLiteral("aqi"), QStringLiteral("Open Air Quality Map →")},
        {QStringLiteral("dust"), QStringLiteral("Open Dust Plumes →")},
        {QStringLiteral("pollen"), QStringLiteral("Open Pollen Map →")},
        {QStringLiteral("lightning"), QStringLiteral("Open Live Lightning →")},
        {QStringLiteral("storms"), QStringLiteral("Open Storm Cells →")},
        {QStringLiteral("fires"), QStringLiteral("Open Active Wildfires →")},
        {QStringLiteral("us_alerts"), QStringLiteral("Open NWS Alerts →")},
    };
    return labels.value(layerId, QStringLiteral("Open Live Moving Radar →"));
}

QVariantMap MapLayerCatalog::legendSpecForLayer(const QString &layerId,
                                                const QString &radarSource,
                                                const LocationInfo &location,
                                                bool imperial)
{
    const bool inEumetsat = GeoRegion::isEumetsatDisk(location);
    auto grad = [](const QString &title,
                   const QString &unit,
                   const QString &compactMin,
                   const QString &compactMax,
                   const QVariantList &stops,
                   const QVariantList &ticks,
                   bool bordered = false) {
        return QVariantMap{
            {QStringLiteral("type"), QStringLiteral("gradient")},
            {QStringLiteral("title"), title},
            {QStringLiteral("unit"), unit},
            {QStringLiteral("compactMin"), compactMin},
            {QStringLiteral("compactMax"), compactMax},
            {QStringLiteral("stops"), stops},
            {QStringLiteral("ticks"), ticks},
            {QStringLiteral("bordered"), bordered},
        };
    };

    if (layerId == QStringLiteral("satellite")) {
        return grad(QStringLiteral("IR Satellite Cloud Tops"),
                    QStringLiteral("Cold Tops"),
                    QStringLiteral("Warm"),
                    QStringLiteral("Cold"),
                    makeStops({{0.0, "#1e293b"}, {0.5, "#94a3b8"}, {1.0, "#ffffff"}}),
                    makeStrings({"Clear/Warm", "Mid Cloud", "Cold Tops"}),
                    true);
    }
    if (layerId == QStringLiteral("lightning")) {
        return grad(QStringLiteral("Live Lightning"),
                    QStringLiteral("flashes / 5m"),
                    QStringLiteral("Low"),
                    QStringLiteral("High"),
                    makeStops({{0.0, "#ffffc9"}, {0.25, "#fed471"}, {0.50, "#fd8e3c"}, {0.75, "#e41d1c"}, {1.0, "#8b0026"}}),
                    makeStrings({"1", "5", "10", "15", "20+"}));
    }
    if (layerId == QStringLiteral("fires")) {
        return grad(QStringLiteral("Active Wildfires (FRP)"),
                    QStringLiteral("MW"),
                    QStringLiteral("Low"),
                    QStringLiteral("High"),
                    makeStops({{0.0, "#ffffc9"}, {0.25, "#fed471"}, {0.50, "#fd8e3c"}, {0.75, "#e41d1c"}, {1.0, "#8b0026"}}),
                    makeStrings({"0", "50", "100", "150", "200", "255+"}));
    }
    if (layerId == QStringLiteral("storms")) {
        return QVariantMap{
            {QStringLiteral("type"), QStringLiteral("outline")},
            {QStringLiteral("title"), QStringLiteral("Storm Cells (RDT)")},
            {QStringLiteral("unit"), QStringLiteral("EU/Africa")},
            {QStringLiteral("outlineColor"), QStringLiteral("#ff0000")},
            {QStringLiteral("outlineLabel"), QStringLiteral("Active convective storm cell outline")},
            {QStringLiteral("ticks"), QVariantList{}},
        };
    }
    if (layerId == QStringLiteral("us_alerts")) {
        return QVariantMap{
            {QStringLiteral("type"), QStringLiteral("swatches")},
            {QStringLiteral("title"), QStringLiteral("NOAA NWS Alerts")},
            {QStringLiteral("unit"), QStringLiteral("Live WWA")},
            {QStringLiteral("swatches"), makeSwatches({"#38bdf8", "#facc15", "#ef4444", "#d946ef"})},
            {QStringLiteral("ticks"), makeStrings({"Advisory", "Watch", "Warning", "Extreme"})},
        };
    }
    if (layerId == QStringLiteral("wind")) {
        return grad(QStringLiteral("Wind Speed"),
                    imperial ? QStringLiteral("mph") : QStringLiteral("km/h"),
                    QStringLiteral("Calm"),
                    imperial ? QStringLiteral("40+ mph") : QStringLiteral("65+ km/h"),
                    makeStops({{0.0, "#7dd3fc"}, {0.25, "#4ade80"}, {0.50, "#facc15"}, {0.75, "#fb923c"}, {1.0, "#f472b6"}}),
                    imperial ? makeStrings({"0", "8", "16", "27", "40+"}) : makeStrings({"0", "13", "25", "43", "65+"}));
    }
    if (layerId == QStringLiteral("gusts")) {
        return grad(QStringLiteral("Wind Gusts"),
                    imperial ? QStringLiteral("mph") : QStringLiteral("km/h"),
                    imperial ? QStringLiteral("17") : QStringLiteral("28"),
                    imperial ? QStringLiteral("72+ mph") : QStringLiteral("117+ km/h"),
                    makeStops({{0.00, "#cbe4fe"}, {0.18, "#97fa97"}, {0.34, "#fefdcb"}, {0.50, "#fecb0f"},
                               {0.66, "#fe9833"}, {0.80, "#ff0000"}, {0.92, "#b300b3"}, {1.00, "#111111"}}),
                    imperial ? makeStrings({"17", "29", "46", "63", "72+"}) : makeStrings({"28", "46", "74", "102", "117+"}));
    }
    if (layerId == QStringLiteral("temp")) {
        return grad(QStringLiteral("Temperature"),
                    imperial ? QStringLiteral("°F") : QStringLiteral("°C"),
                    imperial ? QStringLiteral("-40°F") : QStringLiteral("-40°"),
                    imperial ? QStringLiteral("104°F") : QStringLiteral("+40°"),
                    makeStops({{0.00, "#00008a"}, {0.13, "#0000db"}, {0.25, "#0081fd"}, {0.38, "#2cf995"},
                               {0.50, "#bafd43"}, {0.63, "#fdb200"}, {0.75, "#f92500"}, {0.88, "#a40000"}, {1.00, "#6d0000"}}),
                    imperial ? makeStrings({"-40°", "-4°", "32°", "68°", "104°"}) : makeStrings({"-40°", "-20°", "0°", "20°", "40°"}));
    }
    if (layerId == QStringLiteral("pressure")) {
        return grad(QStringLiteral("Pressure & Isobars"),
                    QStringLiteral("hPa (4hPa)"),
                    QStringLiteral("940"),
                    QStringLiteral("1080 hPa"),
                    makeStops({{0.00, "#000086"}, {0.13, "#0000be"}, {0.25, "#0043ef"}, {0.38, "#13baea"},
                               {0.50, "#7ffd7f"}, {0.63, "#e8c115"}, {0.75, "#f14800"}, {0.88, "#c20000"}, {1.00, "#950000"}}),
                    makeStrings({"940 L", "975", "1010", "1045", "1080 H"}));
    }
    if (layerId == QStringLiteral("clouds")) {
        return grad(QStringLiteral("Cloud Cover"),
                    QStringLiteral("%"),
                    QStringLiteral("0%"),
                    QStringLiteral("100%"),
                    makeStops({{0.00, "#202020"}, {0.25, "#4e4e4e"}, {0.50, "#868686"}, {0.75, "#c6c6c6"}, {1.00, "#f5f5f5"}}),
                    makeStrings({"0%", "25%", "50%", "75%", "100%"}),
                    true);
    }
    if (layerId == QStringLiteral("precip")) {
        return grad(QStringLiteral("Rain Forecast"),
                    imperial ? QStringLiteral("in/h") : QStringLiteral("mm/h"),
                    QStringLiteral("0"),
                    imperial ? QStringLiteral("2+ in/h") : QStringLiteral("50+ mm/h"),
                    makeStops({{0.00, "#00007f"}, {0.14, "#0000e7"}, {0.28, "#007efd"}, {0.42, "#19fce4"},
                               {0.56, "#98fd65"}, {0.70, "#fde400"}, {0.82, "#fd6500"}, {0.92, "#e70000"}, {1.00, "#7f0000"}}),
                    imperial ? makeStrings({"0.001", "0.004", "0.02", "0.2", "0.8", "2+"})
                             : makeStrings({"0.01", "0.1", "0.5", "5", "20", "50+"}));
    }
    if (layerId == QStringLiteral("snow")) {
        return grad(QStringLiteral("Snowfall"),
                    imperial ? QStringLiteral("in/h") : QStringLiteral("cm/h"),
                    QStringLiteral("0.1"),
                    imperial ? QStringLiteral("40+ in/h") : QStringLiteral("100+ cm/h"),
                    makeStops({{0.00, "#00009e"}, {0.13, "#000ae1"}, {0.25, "#0082fd"}, {0.38, "#28f3d5"},
                               {0.50, "#a3fd5a"}, {0.63, "#f8ce05"}, {0.75, "#fd4f00"}, {0.88, "#d00300"}, {1.00, "#9e0000"}}),
                    imperial ? makeStrings({"0.04", "0.4", "2", "4", "10", "40+"})
                             : makeStrings({"0.1", "1", "5", "10", "25", "100+"}));
    }
    if (layerId == QStringLiteral("humidity")) {
        return grad(QStringLiteral("Relative Humidity"),
                    QStringLiteral("%"),
                    QStringLiteral("0%"),
                    QStringLiteral("100%"),
                    makeStops({{0.00, "#e5e7eb"}, {0.13, "#0000b5"}, {0.25, "#0049fd"}, {0.38, "#04fcfa"},
                               {0.50, "#98fd65"}, {0.63, "#fdcc00"}, {0.75, "#fd3a00"}, {0.88, "#b30000"}, {1.00, "#740000"}}),
                    makeStrings({"0%", "25%", "50%", "75%", "100%"}));
    }
    if (layerId == QStringLiteral("uv")) {
        return grad(QStringLiteral("UV Index"),
                    QStringLiteral("Index"),
                    QStringLiteral("0"),
                    QStringLiteral("21"),
                    makeStops({{0.00, "#96d600"}, {0.13, "#f6e948"}, {0.25, "#eba054"}, {0.38, "#d9291c"},
                               {0.50, "#4b1e87"}, {0.63, "#8f63cc"}, {0.75, "#d4a7fe"}, {0.88, "#fed5fe"}, {1.00, "#fefefe"}}),
                    makeStrings({"1", "5", "9", "13", "17", "21"}));
    }
    if (layerId == QStringLiteral("aqi")) {
        return grad(QStringLiteral("Air Quality (Live Stations)"),
                    QStringLiteral("US EPA AQI"),
                    QStringLiteral("Good"),
                    QStringLiteral("Haz"),
                    makeStops({{0.0, "#22c55e"}, {0.3, "#facc15"}, {0.6, "#f97316"}, {0.82, "#ef4444"}, {1.0, "#9333ea"}}),
                    makeStrings({"0 Good", "50 Mod", "100 USG", "150 Unh", "200+ Haz"}));
    }
    if (layerId == QStringLiteral("pollen")) {
        return grad(QStringLiteral("Pollen (Europe)"),
                    QStringLiteral("grains/m³"),
                    QStringLiteral("Low"),
                    QStringLiteral("High"),
                    makeStops({{0.00, "#86efac"}, {0.33, "#facc15"}, {0.67, "#f97316"}, {1.00, "#dc2626"}}),
                    makeStrings({"Low", "Mod", "High", "V.High"}));
    }
    if (layerId == QStringLiteral("dust")) {
        if (inEumetsat) {
            return QVariantMap{
                {QStringLiteral("type"), QStringLiteral("swatches")},
                {QStringLiteral("title"), QStringLiteral("Dust Plumes")},
                {QStringLiteral("unit"), QStringLiteral("MTG Dust RGB")},
                {QStringLiteral("swatches"), makeSwatches({"#0d9488", "#65a30d", "#991b1b", "#ec4899"})},
                {QStringLiteral("ticks"), makeStrings({"Clear/Low", "Cirrus", "High Cloud", "Dust Plume"})},
            };
        }
        return grad(QStringLiteral("Dust Plumes"),
                    QStringLiteral("MODIS AOD"),
                    QStringLiteral("Low"),
                    QStringLiteral("High"),
                    makeStops({{0.00, "#fffdcd"}, {0.25, "#ffcd50"}, {0.50, "#ff731e"}, {0.75, "#e3110b"}, {1.00, "#7d000e"}}),
                    makeStrings({"0.0", "0.2", "0.4", "0.6", "1.0+"}));
    }

    // Radar source-specific legends
    if (radarSource == QStringLiteral("fmi_fi")) {
        return grad(QStringLiteral("FMI Finland Radar"),
                    QStringLiteral("dBZ"),
                    QStringLiteral("Light"),
                    QStringLiteral("Heavy"),
                    makeStops({{0.00, "#7dd3fc"}, {0.20, "#38bdf8"}, {0.38, "#22c55e"}, {0.55, "#eab308"},
                               {0.72, "#f97316"}, {0.88, "#ef4444"}, {1.00, "#a855f7"}}),
                    makeStrings({"5", "15", "25", "35", "45", "55+"}));
    }
    if (radarSource == QStringLiteral("eumetsat_rain")) {
        return grad(QStringLiteral("EUMETSAT Rain Rate"),
                    imperial ? QStringLiteral("in/h") : QStringLiteral("mm/h"),
                    QStringLiteral("0"),
                    imperial ? QStringLiteral("2.0+ in/h") : QStringLiteral("50+ mm/h"),
                    makeStops({{0.00, "#ccffcc"}, {0.08, "#99e599"}, {0.14, "#66cc66"}, {0.19, "#33b233"},
                               {0.21, "#3399cc"}, {0.30, "#3366ff"}, {0.40, "#0000ff"}, {0.50, "#6600cc"},
                               {0.60, "#9933cc"}, {0.80, "#cc0099"}, {0.96, "#cc0099"}, {1.00, "#7f007f"}}),
                    imperial ? makeStrings({"0", "0.4", "0.8", "1.2", "1.6", "2.0+"})
                             : makeStrings({"0", "10", "20", "30", "40", "50+"}));
    }
    if (radarSource == QStringLiteral("dwd_eu")) {
        return grad(QStringLiteral("DWD Rain Radar"),
                    imperial ? QStringLiteral("in/h") : QStringLiteral("mm/h"),
                    QStringLiteral("Light"),
                    QStringLiteral("Heavy"),
                    makeStops({{0.00, "#33ffff"}, {0.14, "#019934"}, {0.29, "#99cc01"}, {0.43, "#ffff01"},
                               {0.57, "#ff8901"}, {0.71, "#fe0000"}, {0.86, "#cc0098"}, {0.93, "#6600cb"}, {1.00, "#0000fe"}}),
                    imperial ? makeStrings({"0.01", "0.04", "0.2", "0.6", "1.8", "6+"})
                             : makeStrings({"0.1", "1", "5", "15", "45", "150+"}));
    }
    if (radarSource == QStringLiteral("geomet_ca")) {
        return grad(QStringLiteral("MSC GeoMet Radar"),
                    imperial ? QStringLiteral("in/h") : QStringLiteral("mm/h"),
                    QStringLiteral("Light"),
                    QStringLiteral("Heavy"),
                    makeStops({{0.00, "#92c9fe"}, {0.12, "#00a9e5"}, {0.20, "#00e737"}, {0.32, "#009800"},
                               {0.44, "#f3f800"}, {0.56, "#feb200"}, {0.66, "#fe4000"}, {0.78, "#f6069d"},
                               {0.88, "#6c069f"}, {1.00, "#300049"}}),
                    imperial ? makeStrings({"0.01", "0.08", "0.3", "1.0", "2.5", "8+"})
                             : makeStrings({"0.1", "2", "8", "24", "64", "200+"}));
    }
    if (radarSource == QStringLiteral("nexrad")) {
        return grad(QStringLiteral("NEXRAD Reflectivity"),
                    QStringLiteral("dBZ"),
                    QStringLiteral("Light"),
                    QStringLiteral("Heavy"),
                    makeStops({{0.00, "#64a0c8"}, {0.14, "#04e9e7"}, {0.32, "#00ff00"}, {0.50, "#009000"},
                               {0.66, "#ffff00"}, {0.76, "#ff9000"}, {0.88, "#ff0000"}, {1.00, "#ff00ff"}}),
                    makeStrings({"10", "25", "40", "50", "65+"}));
    }
    return grad(QStringLiteral("Precipitation Radar"),
                QStringLiteral("Intensity"),
                QStringLiteral("Light"),
                QStringLiteral("Heavy"),
                makeStops({{0.00, "#88ddee"}, {0.25, "#0099ff"}, {0.48, "#0055cc"}, {0.65, "#ffee00"},
                           {0.80, "#ff8800"}, {0.92, "#dd0000"}, {1.00, "#cc00aa"}}),
                makeStrings({"Light", "Mod", "Heavy", "Intense", "Hail"}));
}

QString MapLayerCatalog::basemapUrlTemplate(const QString &mapTheme, bool isDarkUi)
{
    if (mapTheme == QStringLiteral("osm")) {
        return QStringLiteral("https://tile.openstreetmap.org/{z}/{x}/{y}.png");
    }
    if (mapTheme == QStringLiteral("satellite")) {
        return QStringLiteral(
            "https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{z}/{y}/{x}");
    }
    const bool useDark = (mapTheme == QStringLiteral("dark"))
        || (mapTheme == QStringLiteral("auto") && isDarkUi);
    if (useDark) {
        return QStringLiteral(
            "https://server.arcgisonline.com/ArcGIS/rest/services/Canvas/World_Dark_Gray_Base/MapServer/tile/{z}/{y}/{x}");
    }
    return QStringLiteral(
        "https://server.arcgisonline.com/ArcGIS/rest/services/World_Street_Map/MapServer/tile/{z}/{y}/{x}");
}

QString MapLayerCatalog::basemapOverlayUrlTemplate(const QString &mapTheme, bool isDarkUi)
{
    if (mapTheme == QStringLiteral("osm")) {
        return {};
    }
    const bool useDark = (mapTheme == QStringLiteral("dark"))
        || (mapTheme == QStringLiteral("auto") && isDarkUi);
    if (useDark || mapTheme == QStringLiteral("satellite")) {
        return QStringLiteral(
            "https://server.arcgisonline.com/ArcGIS/rest/services/Canvas/World_Dark_Gray_Reference/MapServer/tile/{z}/{y}/{x}");
    }
    return {};
}

QString MapLayerCatalog::basemapAttribution(const QString &mapTheme)
{
    if (mapTheme == QStringLiteral("osm")) {
        return QStringLiteral("© OpenStreetMap contributors");
    }
    return QStringLiteral("Tiles © Esri");
}

} // namespace PlasmaCast
