#include "RadarTimelineModel.h"
#include "TileImageProvider.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimeZone>
#include <QUrl>
#include <algorithm>

namespace PlasmaCast {

RadarTimelineModel::RadarTimelineModel(QNetworkAccessManager *nam, QObject *parent)
    : QAbstractListModel(parent)
    , m_nam(nam)
{
    m_playbackTimer.setInterval(m_playbackIntervalMs);
    connect(&m_playbackTimer, &QTimer::timeout, this, &RadarTimelineModel::onPlaybackTick);

    // Periodic refresh is coordinated by WeatherController using the user's
    // configurable refreshIntervalMinutes setting (default 30 min, min 5 min).
    m_rateLimitTimer.setInterval(1000);
    connect(&m_rateLimitTimer, &QTimer::timeout, this, &RadarTimelineModel::onRateLimitTick);

    connect(TileImageProvider::notifier(),
            &TileEventNotifier::hostRateLimited,
            this,
            [this](const QString &host, int retryAfterSeconds) {
                const bool matchesActive = (m_activeSource == QStringLiteral("rainviewer")
                                            && host.contains(QStringLiteral("rainviewer")))
                    || (m_activeSource == QStringLiteral("nexrad")
                        && host.contains(QStringLiteral("iastate")))
                    || ((m_activeSource == QStringLiteral("eumetsat_rain")
                         || m_activeSource == QStringLiteral("eumetsat_lightning"))
                        && host.contains(QStringLiteral("eumetsat")))
                    || (m_activeSource == QStringLiteral("dwd_eu")
                        && host.contains(QStringLiteral("dwd.de")))
                    || (m_activeSource == QStringLiteral("geomet_ca")
                        && host.contains(QStringLiteral("weather.gc.ca")))
                    || (m_activeSource == QStringLiteral("owm")
                        && host.contains(QStringLiteral("openweathermap")));
                if (matchesActive) {
                    notifyRateLimited(retryAfterSeconds);
                }
            });
}

int RadarTimelineModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_frames.size());
}

QVariant RadarTimelineModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_frames.size()) {
        return {};
    }
    const RadarFrame &f = m_frames.at(index.row());
    switch (role) {
    case TimestampRole:
        return f.timestampUtc;
    case LabelRole:
        return f.label;
    case TileUrlTemplateRole:
        return f.tileUrlTemplate;
    case MaxNativeZoomRole:
        return f.maxNativeZoom;
    case SourceRole:
        return f.source;
    case IsForecastRole:
        return f.isForecast;
    case ForecastKindRole:
        return f.forecastKind;
    case ForecastOffsetMinutesRole:
        return f.forecastOffsetMinutes;
    default:
        return {};
    }
}

QHash<int, QByteArray> RadarTimelineModel::roleNames() const
{
    return {
        {TimestampRole, QByteArrayLiteral("timestamp")},
        {LabelRole, QByteArrayLiteral("label")},
        {TileUrlTemplateRole, QByteArrayLiteral("tileUrlTemplate")},
        {MaxNativeZoomRole, QByteArrayLiteral("maxNativeZoom")},
        {SourceRole, QByteArrayLiteral("source")},
        {IsForecastRole, QByteArrayLiteral("isForecast")},
        {ForecastKindRole, QByteArrayLiteral("forecastKind")},
        {ForecastOffsetMinutesRole, QByteArrayLiteral("forecastOffsetMinutes")},
    };
}

void RadarTimelineModel::setCurrentIndex(int index)
{
    if (m_frames.isEmpty()) {
        return;
    }
    const int clamped = std::clamp(index, 0, static_cast<int>(m_frames.size()) - 1);
    if (m_currentIndex == clamped) {
        return;
    }
    m_currentIndex = clamped;
    Q_EMIT currentFrameChanged();
    Q_EMIT attributionChanged();
}

void RadarTimelineModel::setPlaying(bool playing)
{
    if (m_frames.size() <= 1) {
        playing = false;
    }
    if (m_playing == playing) {
        return;
    }
    m_playing = playing;
    if (m_playing) {
        m_playbackTimer.start();
    } else {
        m_playbackTimer.stop();
    }
    Q_EMIT playingChanged();
}

void RadarTimelineModel::setActiveSource(const QString &source)
{
    if (source.isEmpty() || m_activeSource == source) {
        return;
    }
    m_activeSource = source;
    clearRateLimit();
    Q_EMIT sourceChanged();
    Q_EMIT attributionChanged();
    refresh();
}

void RadarTimelineModel::setOwmLayer(const QString &layer)
{
    if (layer.isEmpty() || m_owmLayer == layer) {
        return;
    }
    m_owmLayer = layer;
    Q_EMIT sourceChanged();
    if (m_activeSource == QStringLiteral("owm")) {
        refresh();
    }
}

void RadarTimelineModel::setOwmApiKey(const QString &apiKey)
{
    const QString trimmed = apiKey.trimmed();
    if (m_owmApiKey == trimmed) {
        return;
    }
    m_owmApiKey = trimmed;
    if (m_activeSource == QStringLiteral("owm")) {
        refresh();
    }
}

void RadarTimelineModel::setOpacity(double opacity)
{
    const double clamped = std::clamp(opacity, 0.1, 1.0);
    if (qFuzzyCompare(m_opacity, clamped)) {
        return;
    }
    m_opacity = clamped;
    Q_EMIT opacityChanged();
}

void RadarTimelineModel::setPlaybackIntervalMs(int ms)
{
    const int clamped = std::clamp(ms, 150, 2000);
    if (m_playbackIntervalMs == clamped) {
        return;
    }
    m_playbackIntervalMs = clamped;
    m_playbackTimer.setInterval(m_playbackIntervalMs);
    Q_EMIT playbackIntervalChanged();
}

QString RadarTimelineModel::currentTileUrlTemplate() const
{
    if (m_currentIndex >= 0 && m_currentIndex < m_frames.size()) {
        return m_frames.at(m_currentIndex).tileUrlTemplate;
    }
    return {};
}

int RadarTimelineModel::currentMaxNativeZoom() const
{
    if (m_currentIndex >= 0 && m_currentIndex < m_frames.size()) {
        return m_frames.at(m_currentIndex).maxNativeZoom;
    }
    return 7;
}

QString RadarTimelineModel::currentTimestampLabel() const
{
    if (m_currentIndex >= 0 && m_currentIndex < m_frames.size()) {
        return m_frames.at(m_currentIndex).label;
    }
    return QStringLiteral("--:--");
}

bool RadarTimelineModel::currentIsForecast() const
{
    if (m_currentIndex >= 0 && m_currentIndex < m_frames.size()) {
        return m_frames.at(m_currentIndex).isForecast;
    }
    return false;
}

QString RadarTimelineModel::currentForecastKind() const
{
    if (m_currentIndex >= 0 && m_currentIndex < m_frames.size()) {
        return m_frames.at(m_currentIndex).forecastKind;
    }
    return {};
}

int RadarTimelineModel::currentForecastOffsetMinutes() const
{
    if (m_currentIndex >= 0 && m_currentIndex < m_frames.size()) {
        return m_frames.at(m_currentIndex).forecastOffsetMinutes;
    }
    return 0;
}

bool RadarTimelineModel::hasForecastFrames() const
{
    for (const RadarFrame &f : m_frames) {
        if (f.isForecast) {
            return true;
        }
    }
    return false;
}

void RadarTimelineModel::setFutureRadarEnabled(bool enabled)
{
    if (m_futureRadarEnabled == enabled) {
        return;
    }
    m_futureRadarEnabled = enabled;
    Q_EMIT futureRadarEnabledChanged();
    refresh();
}

QString RadarTimelineModel::attribution() const
{
    if (currentIsForecast()) {
        const QString kind = currentForecastKind();
        if (kind == QStringLiteral("model")) {
            if (m_activeSource == QStringLiteral("nexrad")) {
                return QStringLiteral("Future Radar: NOAA / IEM HRRR 3km (+15m..+2h)");
            }
            if (m_activeSource == QStringLiteral("dwd_eu")) {
                return QStringLiteral("Future Radar: DWD RV 1km Nowcast (+15m..+2h)");
            }
        }
        if (kind == QStringLiteral("advect")) {
            return QStringLiteral("Projected Radar: Optical-Flow Nowcast (+10m..+60m)");
        }
    }
    if (m_activeSource == QStringLiteral("eumetsat_rain")) {
        return QStringLiteral("Rain: EUMETSAT MTG (Europe/Africa, 10m)");
    }
    if (m_activeSource == QStringLiteral("eumetsat_lightning")) {
        return QStringLiteral("Lightning: EUMETSAT MTG LI (Europe/Africa, 5m)");
    }
    if (m_activeSource == QStringLiteral("dwd_eu")) {
        return QStringLiteral("Radar: DWD Niederschlagsradar (Central EU, 5m)");
    }
    if (m_activeSource == QStringLiteral("nexrad")) {
        return QStringLiteral("Radar: IEM / NOAA NEXRAD (US, 5m)");
    }
    if (m_activeSource == QStringLiteral("geomet_ca")) {
        return QStringLiteral("Radar: MSC GeoMet Canada (1km, 6m)");
    }
    if (m_activeSource == QStringLiteral("owm")) {
        return QStringLiteral("Overlay: OpenWeatherMap");
    }
    return QStringLiteral("Radar: RainViewer (Global, Past 60m)");
}

QVariantList RadarTimelineModel::framesAsVariant() const
{
    QVariantList out;
    out.reserve(m_frames.size());
    for (const RadarFrame &f : m_frames) {
        out.append(QVariantMap{
            {QStringLiteral("timestamp"), f.timestampUtc.toSecsSinceEpoch()},
            {QStringLiteral("label"), f.label},
            {QStringLiteral("tileUrlTemplate"), f.tileUrlTemplate},
            {QStringLiteral("maxNativeZoom"), f.maxNativeZoom},
            {QStringLiteral("source"), f.source},
            {QStringLiteral("isForecast"), f.isForecast},
            {QStringLiteral("forecastKind"), f.forecastKind},
            {QStringLiteral("forecastOffsetMinutes"), f.forecastOffsetMinutes},
        });
    }
    return out;
}

void RadarTimelineModel::refresh()
{
    if (m_activeReply) {
        QNetworkReply *oldReply = m_activeReply;
        m_activeReply = nullptr;
        oldReply->disconnect(this);
        oldReply->abort();
        oldReply->deleteLater();
    }

    if (m_activeSource == QStringLiteral("eumetsat_rain")) {
        setError({});
        setFrames(buildEumetsatRainFrames(QDateTime::currentDateTimeUtc(), m_futureRadarEnabled));
        return;
    }

    if (m_activeSource == QStringLiteral("eumetsat_lightning")) {
        setError({});
        setFrames(buildEumetsatLightningFrames(QDateTime::currentDateTimeUtc()));
        return;
    }

    if (m_activeSource == QStringLiteral("dwd_eu")) {
        setError({});
        setFrames(buildDwdEuropeFrames(QDateTime::currentDateTimeUtc(), m_futureRadarEnabled));
        return;
    }

    if (m_activeSource == QStringLiteral("nexrad")) {
        setError({});
        setFrames(buildIemNexradFrames(QDateTime::currentDateTimeUtc(), m_futureRadarEnabled));
        return;
    }

    if (m_activeSource == QStringLiteral("geomet_ca")) {
        setError({});
        setFrames(buildGeoMetCanadaFrames(QDateTime::currentDateTimeUtc(), m_futureRadarEnabled));
        return;
    }

    if (m_activeSource == QStringLiteral("owm")) {
        if (m_owmApiKey.isEmpty()) {
            setFrames({});
            setError(QStringLiteral("OpenWeatherMap API key required for OWM map layers. Configure one in Settings."));
            return;
        }
        setError({});
        setFrames(buildOwmLayerFrames(m_owmLayer, m_owmApiKey, QDateTime::currentDateTimeUtc()));
        return;
    }

    fetchRainViewer();
}

void RadarTimelineModel::togglePlayback()
{
    setPlaying(!m_playing);
}

void RadarTimelineModel::stepForward()
{
    if (m_frames.isEmpty()) {
        return;
    }
    setCurrentIndex((m_currentIndex + 1) % static_cast<int>(m_frames.size()));
}

void RadarTimelineModel::stepBackward()
{
    if (m_frames.isEmpty()) {
        return;
    }
    setCurrentIndex((m_currentIndex - 1 + static_cast<int>(m_frames.size()))
                    % static_cast<int>(m_frames.size()));
}

QString RadarTimelineModel::rateLimitMessage() const
{
    if (m_rateLimitSeconds <= 0) {
        return {};
    }
    const QString provider = sourceDisplayName(m_activeSource);
    return QStringLiteral("%1 rate limit reached (HTTP 429). Please be patient and try again in %2s.")
        .arg(provider)
        .arg(m_rateLimitSeconds);
}

void RadarTimelineModel::notifyRateLimited(int retryAfterSeconds)
{
    const int clamped = std::clamp(retryAfterSeconds, 5, 300);
    if (m_playing) {
        setPlaying(false);
    }
    if (clamped > m_rateLimitSeconds) {
        m_rateLimitSeconds = clamped;
    } else if (m_rateLimitSeconds == 0) {
        m_rateLimitSeconds = clamped;
    }
    if (!m_rateLimitTimer.isActive()) {
        m_rateLimitTimer.start();
    }
    Q_EMIT rateLimitChanged();
}

void RadarTimelineModel::clearRateLimit()
{
    if (m_rateLimitSeconds == 0 && !m_rateLimitTimer.isActive()) {
        return;
    }
    m_rateLimitTimer.stop();
    m_rateLimitSeconds = 0;
    Q_EMIT rateLimitChanged();
}

void RadarTimelineModel::onRateLimitTick()
{
    if (m_rateLimitSeconds > 1) {
        --m_rateLimitSeconds;
        Q_EMIT rateLimitChanged();
        return;
    }
    clearRateLimit();
    refresh();
}

void RadarTimelineModel::onPlaybackTick()
{
    if (m_frames.size() <= 1) {
        setPlaying(false);
        return;
    }
    stepForward();
}

void RadarTimelineModel::fetchRainViewer()
{
    if (!m_nam) {
        return;
    }
    m_loading = true;
    Q_EMIT loadingChanged();

    QNetworkRequest req{QUrl(QStringLiteral("https://api.rainviewer.com/public/weather-maps.json"))};
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));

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
                const qint64 retryAfter = reply->rawHeader("Retry-After").toLongLong();
                notifyRateLimited(static_cast<int>(retryAfter > 0 ? retryAfter : 60));
                return;
            }
            setError(QStringLiteral("RainViewer error: %1").arg(reply->errorString()));
            return;
        }

        QString err;
        const QVector<RadarFrame> frames = parseRainViewerManifest(reply->readAll(), &err, m_futureRadarEnabled);
        if (!err.isEmpty()) {
            setError(err);
            return;
        }
        setError({});
        setFrames(frames);
    });
}

void RadarTimelineModel::setFrames(const QVector<RadarFrame> &frames)
{
    beginResetModel();
    m_frames = frames;
    m_nowIndex = 0;
    for (int i = 0; i < m_frames.size(); ++i) {
        if (!m_frames.at(i).isForecast) {
            m_nowIndex = i;
        }
    }
    m_currentIndex = m_frames.isEmpty() ? 0 : m_nowIndex;
    endResetModel();

    if (m_frames.size() <= 1 && m_playing) {
        setPlaying(false);
    }

    Q_EMIT framesChanged();
    Q_EMIT currentFrameChanged();
    Q_EMIT attributionChanged();
}

void RadarTimelineModel::setError(const QString &err)
{
    if (m_errorString == err) {
        return;
    }
    m_errorString = err;
    Q_EMIT errorChanged();
}

void RadarTimelineModel::appendOpticalFlowForecastFrames(QVector<RadarFrame> &frames, int stepMinutes, int count)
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

QVector<RadarFrame> RadarTimelineModel::parseRainViewerManifest(const QByteArray &data,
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
    const QJsonObject radarObj = root.value(QStringLiteral("radar")).toObject();
    const QJsonArray pastArr = radarObj.value(QStringLiteral("past")).toArray();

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
        // RainViewer free tier (2026): Universal Blue (scheme 2), smooth=1, snow=1, max native zoom=7
        frame.tileUrlTemplate = QStringLiteral("%1%2/256/{z}/{x}/{y}/2/1_1.png").arg(host, path);
        frame.maxNativeZoom = 7;
        frame.source = QStringLiteral("rainviewer");
        result.append(frame);
    }

    // Keep the most recent 6 frames (~60 min) so full-screen playback stays
    // well below RainViewer's free-tier IP rate limit and caches cleanly.
    if (result.size() > 6) {
        result = result.mid(result.size() - 6);
    }

    if (result.isEmpty() && errorOut) {
        *errorOut = QStringLiteral("No radar frames returned by RainViewer.");
    } else if (includeFuture && result.size() >= 2) {
        appendOpticalFlowForecastFrames(result, 10, 6);
    }
    return result;
}

QVector<RadarFrame> RadarTimelineModel::buildIemNexradFrames(const QDateTime &nowUtc, bool includeFuture)
{
    QVector<RadarFrame> frames;
    // Align to 5-minute intervals: -50m .. -05m + latest (11 observed frames)
    const qint64 secs = nowUtc.toSecsSinceEpoch();
    const qint64 alignedSecs = (secs / 300) * 300;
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

    // Tier 1 Official Future Radar: IEM / NOAA HRRR 3 km Simulated Composite Reflectivity (+15m..+2h)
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

QVector<RadarFrame> RadarTimelineModel::buildEumetsatRainFrames(const QDateTime &nowUtc, bool includeFuture)
{
    // EUMETSAT MTG H40B publishes 10-minute precipitation rate slices (~30m latency)
    const qint64 secs = nowUtc.toSecsSinceEpoch() - 30 * 60;
    const qint64 aligned = (secs / 600) * 600;
    const QDateTime latestUtc = QDateTime::fromSecsSinceEpoch(aligned, QTimeZone::utc());

    QVector<RadarFrame> frames;
    frames.reserve(9 + (includeFuture ? 6 : 0));
    for (int i = 8; i >= 0; --i) {
        const QDateTime ts = latestUtc.addSecs(-i * 600);
        RadarFrame f;
        f.timestampUtc = ts;
        f.label = ts.toLocalTime().toString(QStringLiteral("HH:mm"));
        const QString iso = ts.toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:00.000'Z'"));
        f.tileUrlTemplate = QStringLiteral(
                                "https://view.eumetsat.int/geoserver/wms?service=WMS&version=1.1.1"
                                "&request=GetMap&layers=mtg_fd:h40b&styles=&srs=EPSG:3857"
                                "&bbox={bbox3857}&width=256&height=256&format=image/png"
                                "&transparent=true&time=%1")
                                .arg(iso);
        f.maxNativeZoom = 7;
        f.source = QStringLiteral("eumetsat_rain");
        frames.append(f);
    }
    if (includeFuture) {
        appendOpticalFlowForecastFrames(frames, 10, 6);
    }
    return frames;
}

QVector<RadarFrame> RadarTimelineModel::buildEumetsatLightningFrames(const QDateTime &nowUtc)
{
    // EUMETSAT MTG Lightning Imager publishes 5-minute flash accumulation slices (~15m latency)
    const qint64 secs = nowUtc.toSecsSinceEpoch() - 15 * 60;
    const qint64 aligned = (secs / 300) * 300;
    const QDateTime latestUtc = QDateTime::fromSecsSinceEpoch(aligned, QTimeZone::utc());

    QVector<RadarFrame> frames;
    frames.reserve(10);
    for (int i = 9; i >= 0; --i) {
        const QDateTime ts = latestUtc.addSecs(-i * 300);
        RadarFrame f;
        f.timestampUtc = ts;
        f.label = ts.toLocalTime().toString(QStringLiteral("HH:mm"));
        const QString iso = ts.toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:00.000'Z'"));
        f.tileUrlTemplate = QStringLiteral(
                                "https://view.eumetsat.int/geoserver/wms?service=WMS&version=1.1.1"
                                "&request=GetMap&layers=mtg_fd:li_afa&styles=&srs=EPSG:3857"
                                "&bbox={bbox3857}&width=256&height=256&format=image/png"
                                "&transparent=true&time=%1")
                                .arg(iso);
        f.maxNativeZoom = 7;
        f.source = QStringLiteral("eumetsat_lightning");
        frames.append(f);
    }
    return frames;
}

QVector<RadarFrame> RadarTimelineModel::buildEumetsatIrSatelliteFrames(const QDateTime &nowUtc)
{
    const qint64 secs = nowUtc.toSecsSinceEpoch() - 20 * 60;
    const qint64 aligned = (secs / 600) * 600;
    const QDateTime latestUtc = QDateTime::fromSecsSinceEpoch(aligned, QTimeZone::utc());

    QVector<RadarFrame> frames;
    frames.reserve(8);
    for (int i = 7; i >= 0; --i) {
        const QDateTime ts = latestUtc.addSecs(-i * 600);
        RadarFrame f;
        f.timestampUtc = ts;
        f.label = ts.toLocalTime().toString(QStringLiteral("HH:mm"));
        const QString iso = ts.toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:00.000'Z'"));
        f.tileUrlTemplate = QStringLiteral(
                                "https://view.eumetsat.int/geoserver/wms?service=WMS&version=1.1.1"
                                "&request=GetMap&layers=mtg_fd:ir105_hrfi&styles=&srs=EPSG:3857"
                                "&bbox={bbox3857}&width=256&height=256&format=image/png"
                                "&transparent=true&time=%1")
                                .arg(iso);
        f.maxNativeZoom = 8;
        f.source = QStringLiteral("eumetsat_ir");
        frames.append(f);
    }
    return frames;
}

QVector<RadarFrame> RadarTimelineModel::buildEumetsatDustRgbFrames(const QDateTime &nowUtc)
{
    const qint64 secs = nowUtc.toSecsSinceEpoch() - 25 * 60;
    const qint64 aligned = (secs / 600) * 600;
    const QDateTime latestUtc = QDateTime::fromSecsSinceEpoch(aligned, QTimeZone::utc());

    QVector<RadarFrame> frames;
    frames.reserve(8);
    for (int i = 7; i >= 0; --i) {
        const QDateTime ts = latestUtc.addSecs(-i * 600);
        RadarFrame f;
        f.timestampUtc = ts;
        f.label = ts.toLocalTime().toString(QStringLiteral("HH:mm"));
        const QString iso = ts.toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:00.000'Z'"));
        f.tileUrlTemplate = QStringLiteral(
                                "https://view.eumetsat.int/geoserver/wms?service=WMS&version=1.1.1"
                                "&request=GetMap&layers=mtg_fd:rgb_dust&styles=&srs=EPSG:3857"
                                "&bbox={bbox3857}&width=256&height=256&format=image/png"
                                "&transparent=true&time=%1")
                                .arg(iso);
        f.maxNativeZoom = 7;
        f.source = QStringLiteral("eumetsat_dust");
        frames.append(f);
    }
    return frames;
}

QVector<RadarFrame> RadarTimelineModel::buildNasaAodDustFrames(const QDateTime &nowUtc)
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

QVector<RadarFrame> RadarTimelineModel::buildEumetsatStormCellsFrames(const QDateTime &nowUtc)
{
    const qint64 secs = nowUtc.toSecsSinceEpoch() - 25 * 60;
    const qint64 aligned = (secs / 900) * 900;
    const QDateTime latestUtc = QDateTime::fromSecsSinceEpoch(aligned, QTimeZone::utc());

    QVector<RadarFrame> frames;
    frames.reserve(8);
    for (int i = 7; i >= 0; --i) {
        const QDateTime ts = latestUtc.addSecs(-i * 900);
        RadarFrame f;
        f.timestampUtc = ts;
        f.label = ts.toLocalTime().toString(QStringLiteral("HH:mm"));
        const QString iso = ts.toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:00.000'Z'"));
        f.tileUrlTemplate = QStringLiteral(
                                "https://view.eumetsat.int/geoserver/wms?service=WMS&version=1.1.1"
                                "&request=GetMap&layers=msg_fes:rdt&styles=&srs=EPSG:3857"
                                "&bbox={bbox3857}&width=256&height=256&format=image/png"
                                "&transparent=true&time=%1")
                                .arg(iso);
        f.maxNativeZoom = 7;
        f.source = QStringLiteral("eumetsat_storms");
        frames.append(f);
    }
    return frames;
}

QVector<RadarFrame> RadarTimelineModel::buildEumetsatWildfiresFrames(const QDateTime &nowUtc)
{
    const qint64 secs = nowUtc.toSecsSinceEpoch() - 25 * 60;
    const qint64 aligned = (secs / 600) * 600;
    const QDateTime latestUtc = QDateTime::fromSecsSinceEpoch(aligned, QTimeZone::utc());

    QVector<RadarFrame> frames;
    frames.reserve(6);
    for (int i = 5; i >= 0; --i) {
        const QDateTime ts = latestUtc.addSecs(-i * 600);
        RadarFrame f;
        f.timestampUtc = ts;
        f.label = ts.toLocalTime().toString(QStringLiteral("HH:mm"));
        const QString iso = ts.toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:00.000'Z'"));
        f.tileUrlTemplate = QStringLiteral(
                                "https://view.eumetsat.int/geoserver/wms?service=WMS&version=1.1.1"
                                "&request=GetMap&layers=mtg_fd:frp&styles=&srs=EPSG:3857"
                                "&bbox={bbox3857}&width=256&height=256&format=image/png"
                                "&transparent=true&time=%1")
                                .arg(iso);
        f.maxNativeZoom = 7;
        f.source = QStringLiteral("eumetsat_fires");
        frames.append(f);
    }
    return frames;
}

QVector<RadarFrame> RadarTimelineModel::buildGoesSatelliteFrames(const QDateTime &nowUtc, bool west)
{
    // NASA GIBS NOAA GOES-East / GOES-West Clean Infrared (10-min intervals, ~40m latency)
    const qint64 secs = nowUtc.toSecsSinceEpoch() - 45 * 60;
    const qint64 aligned = (secs / 1800) * 1800; // 30-min steps for snappy 3-hour animation
    const QDateTime latestUtc = QDateTime::fromSecsSinceEpoch(aligned, QTimeZone::utc());
    const QString layer = west ? QStringLiteral("GOES-West_ABI_Band13_Clean_Infrared")
                               : QStringLiteral("GOES-East_ABI_Band13_Clean_Infrared");

    QVector<RadarFrame> frames;
    frames.reserve(7);
    for (int i = 6; i >= 0; --i) {
        const QDateTime ts = latestUtc.addSecs(-i * 1800);
        RadarFrame f;
        f.timestampUtc = ts;
        f.label = ts.toLocalTime().toString(QStringLiteral("HH:mm"));
        const QString iso = ts.toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:00'Z'"));
        f.tileUrlTemplate = QStringLiteral(
                                "https://gibs.earthdata.nasa.gov/wmts/epsg3857/best/%1"
                                "/default/%2/GoogleMapsCompatible_Level6/{z}/{y}/{x}.png")
                                .arg(layer, iso);
        f.maxNativeZoom = 6;
        f.source = west ? QStringLiteral("goes_west") : QStringLiteral("goes_east");
        frames.append(f);
    }
    return frames;
}

QVector<RadarFrame> RadarTimelineModel::buildHimawariSatelliteFrames(const QDateTime &nowUtc)
{
    // NASA GIBS JMA Himawari-9 Clean Infrared (Asia & Oceania, 30-min steps)
    const qint64 secs = nowUtc.toSecsSinceEpoch() - 45 * 60;
    const qint64 aligned = (secs / 1800) * 1800;
    const QDateTime latestUtc = QDateTime::fromSecsSinceEpoch(aligned, QTimeZone::utc());

    QVector<RadarFrame> frames;
    frames.reserve(7);
    for (int i = 6; i >= 0; --i) {
        const QDateTime ts = latestUtc.addSecs(-i * 1800);
        RadarFrame f;
        f.timestampUtc = ts;
        f.label = ts.toLocalTime().toString(QStringLiteral("HH:mm"));
        const QString iso = ts.toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:00'Z'"));
        f.tileUrlTemplate = QStringLiteral(
                                "https://gibs.earthdata.nasa.gov/wmts/epsg3857/best/"
                                "Himawari_AHI_Band13_Clean_Infrared/default/%1/"
                                "GoogleMapsCompatible_Level6/{z}/{y}/{x}.png")
                                .arg(iso);
        f.maxNativeZoom = 6;
        f.source = QStringLiteral("himawari");
        frames.append(f);
    }
    return frames;
}

QVector<RadarFrame> RadarTimelineModel::buildNoaaUsWarningsFrames(const QDateTime &nowUtc)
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

QVector<RadarFrame> RadarTimelineModel::buildWaqiAirQualityFrames(const QDateTime &nowUtc)
{
    RadarFrame f;
    f.timestampUtc = nowUtc;
    f.label = QStringLiteral("Live (%1)").arg(nowUtc.toLocalTime().toString(QStringLiteral("HH:mm")));
    f.tileUrlTemplate = QStringLiteral("https://tiles.aqicn.org/tiles/usepa-aqi/{z}/{x}/{y}.png");
    f.maxNativeZoom = 11;
    f.source = QStringLiteral("waqi");
    return {f};
}

QVector<RadarFrame> RadarTimelineModel::buildDwdEuropeFrames(const QDateTime &nowUtc, bool includeFuture)
{
    // DWD Niederschlagsradar 1km composite updates every 5 minutes (~10m latency)
    const qint64 secs = nowUtc.toSecsSinceEpoch() - 10 * 60;
    const qint64 aligned = (secs / 300) * 300;
    const QDateTime latestUtc = QDateTime::fromSecsSinceEpoch(aligned, QTimeZone::utc());

    QVector<RadarFrame> frames;
    frames.reserve(8 + (includeFuture ? 8 : 0));
    for (int i = 7; i >= 0; --i) {
        const QDateTime ts = latestUtc.addSecs(-i * 300);
        RadarFrame f;
        f.timestampUtc = ts;
        f.label = ts.toLocalTime().toString(QStringLiteral("HH:mm"));
        const QString iso = ts.toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:00.000'Z'"));
        f.tileUrlTemplate = QStringLiteral(
                                "https://maps.dwd.de/geoserver/dwd/wms?service=WMS&version=1.1.1"
                                "&request=GetMap&layers=dwd:Niederschlagsradar&styles=&srs=EPSG:3857"
                                "&bbox={bbox3857}&width=256&height=256&format=image/png"
                                "&transparent=true&time=%1")
                                .arg(iso);
        f.maxNativeZoom = 9;
        f.source = QStringLiteral("dwd_eu");
        frames.append(f);
    }

    // Tier 1 Official Future Radar: DWD RV-Product 1 km seamless radar + ICON-D2 nowcast (+15m..+2h)
    if (includeFuture) {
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

QVector<RadarFrame> RadarTimelineModel::buildGeoMetCanadaFrames(const QDateTime &nowUtc, bool includeFuture)
{
    // MSC GeoMet Canada 1km rain radar updates every 6 minutes (~12m latency)
    const qint64 secs = nowUtc.toSecsSinceEpoch() - 12 * 60;
    const qint64 aligned = (secs / 360) * 360;
    const QDateTime latestUtc = QDateTime::fromSecsSinceEpoch(aligned, QTimeZone::utc());

    QVector<RadarFrame> frames;
    frames.reserve(8 + (includeFuture ? 6 : 0));
    for (int i = 7; i >= 0; --i) {
        const QDateTime ts = latestUtc.addSecs(-i * 360);
        RadarFrame f;
        f.timestampUtc = ts;
        f.label = ts.toLocalTime().toString(QStringLiteral("HH:mm"));
        const QString iso = ts.toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:00'Z'"));
        f.tileUrlTemplate = QStringLiteral(
                                "https://geo.weather.gc.ca/geomet?SERVICE=WMS&VERSION=1.3.0"
                                "&REQUEST=GetMap&LAYERS=RADAR_1KM_RRAI&STYLES=&CRS=EPSG:3857"
                                "&BBOX={bbox3857}&WIDTH=256&HEIGHT=256&FORMAT=image/png"
                                "&TRANSPARENT=TRUE&TIME=%1")
                                .arg(iso);
        f.maxNativeZoom = 9;
        f.source = QStringLiteral("geomet_ca");
        frames.append(f);
    }
    if (includeFuture) {
        appendOpticalFlowForecastFrames(frames, 10, 6);
    }
    return frames;
}

QVector<RadarFrame> RadarTimelineModel::buildGeoMetGdpsFrames(const QString &wmsLayer,
                                                              const QDateTime &nowUtc,
                                                              const QStringList &extraWmsLayers)
{
    // MSC GeoMet GDPS 15 km Global model publishes hourly (PT1H) forecast WMS tiles
    // for the next 72+ hours worldwide — zero API key, pre-rendered raster tiles.
    const qint64 secs = nowUtc.toSecsSinceEpoch();
    const qint64 aligned = (secs / 3600) * 3600;
    const QDateTime startUtc = QDateTime::fromSecsSinceEpoch(aligned, QTimeZone::utc());

    // Stacked vector contour/label layers (e.g. Pressure Isobars + H/L centers) are
    // dynamically contoured by MapServer per GetMap BBOX. Requesting them as 256x256
    // tiles creates visible grid gaps and mismatched contour lines at tile boundaries,
    // so use dynamic {width}x{height} single-image viewport WMS for those layers.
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
        // GDPS is a 15km global model: z=6 is ~2.4km/px (already 6x finer than native grid).
        // Use z=7 only when stacked vector contour/label layers (Pressure Isobars) are attached.
        f.maxNativeZoom = extraWmsLayers.isEmpty() ? 6 : 7;
        f.source = QStringLiteral("geomet_gdps");
        frames.append(f);
    }
    return frames;
}

QVector<RadarFrame> RadarTimelineModel::buildOwmLayerFrames(const QString &layer,
                                                            const QString &apiKey,
                                                            const QDateTime &nowUtc)
{
    QVector<RadarFrame> frames;
    RadarFrame f;
    f.timestampUtc = nowUtc;
    f.label = QStringLiteral("Live (%1)").arg(nowUtc.toLocalTime().toString(QStringLiteral("HH:mm")));
    f.tileUrlTemplate = QStringLiteral("https://tile.openweathermap.org/map/%1/{z}/{x}/{y}.png?appid=%2")
                            .arg(layer, apiKey);
    f.maxNativeZoom = 14;
    f.source = QStringLiteral("owm");
    frames.append(f);
    return frames;
}

QString RadarTimelineModel::detectBestFreeSource(const LocationInfo &location)
{
    const QString cc = location.countryCode.trimmed().toUpper();
    if (cc == QStringLiteral("US") || cc == QStringLiteral("PR")) {
        return QStringLiteral("nexrad");
    }
    if (cc == QStringLiteral("CA")) {
        return QStringLiteral("geomet_ca");
    }

    const double lat = location.latitude;
    const double lon = location.longitude;

    // Continental US / Puerto Rico coordinate fallback if countryCode is missing
    if (cc.isEmpty() && lat >= 24.0 && lat <= 50.0 && lon >= -126.0 && lon <= -66.0) {
        return QStringLiteral("nexrad");
    }

    // Europe, France, UK, Mediterranean, Middle East, Africa (EUMETSAT Meteosat MTG disk)
    if (lat >= -35.0 && lat <= 72.0 && lon >= -25.0 && lon <= 55.0) {
        return QStringLiteral("eumetsat_rain");
    }

    // Rest of world (Asia, Oceania, South America)
    return QStringLiteral("rainviewer");
}

QString RadarTimelineModel::sourceDisplayName(const QString &sourceId)
{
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

} // namespace PlasmaCast
