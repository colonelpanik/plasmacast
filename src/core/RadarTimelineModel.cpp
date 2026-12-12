#include "RadarTimelineModel.h"
#include "HttpUtils.h"
#include "TileImageProvider.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrl>
#include <algorithm>

namespace PlasmaCast {

RadarTimelineModel::RadarTimelineModel(QNetworkAccessManager *nam, QObject *parent)
    : QAbstractListModel(parent)
    , m_nam(nam)
{
    m_playbackTimer.setInterval(m_playbackIntervalMs);
    connect(&m_playbackTimer, &QTimer::timeout, this, &RadarTimelineModel::onPlaybackTick);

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
    return (m_currentIndex >= 0 && m_currentIndex < m_frames.size())
        ? m_frames.at(m_currentIndex).tileUrlTemplate
        : QString();
}

QString RadarTimelineModel::currentNwpTileUrlTemplate() const
{
    return (m_currentIndex >= 0 && m_currentIndex < m_frames.size())
        ? m_frames.at(m_currentIndex).nwpTileUrlTemplate
        : QString();
}

QString RadarTimelineModel::currentNwpNextTileUrlTemplate() const
{
    return (m_currentIndex >= 0 && m_currentIndex < m_frames.size())
        ? m_frames.at(m_currentIndex).nwpNextTileUrlTemplate
        : QString();
}

double RadarTimelineModel::currentNwpHourFraction() const
{
    return (m_currentIndex >= 0 && m_currentIndex < m_frames.size())
        ? m_frames.at(m_currentIndex).nwpHourFraction
        : 0.0;
}

int RadarTimelineModel::currentNwpMaxNativeZoom() const
{
    return (m_currentIndex >= 0 && m_currentIndex < m_frames.size())
        ? m_frames.at(m_currentIndex).nwpMaxNativeZoom
        : 6;
}

int RadarTimelineModel::currentMaxNativeZoom() const
{
    return (m_currentIndex >= 0 && m_currentIndex < m_frames.size())
        ? m_frames.at(m_currentIndex).maxNativeZoom
        : 7;
}

QString RadarTimelineModel::currentTimestampLabel() const
{
    return (m_currentIndex >= 0 && m_currentIndex < m_frames.size())
        ? m_frames.at(m_currentIndex).label
        : QStringLiteral("--:--");
}

bool RadarTimelineModel::currentIsForecast() const
{
    return (m_currentIndex >= 0 && m_currentIndex < m_frames.size())
        ? m_frames.at(m_currentIndex).isForecast
        : false;
}

QString RadarTimelineModel::currentForecastKind() const
{
    return (m_currentIndex >= 0 && m_currentIndex < m_frames.size())
        ? m_frames.at(m_currentIndex).forecastKind
        : QString();
}

int RadarTimelineModel::currentForecastOffsetMinutes() const
{
    return (m_currentIndex >= 0 && m_currentIndex < m_frames.size())
        ? m_frames.at(m_currentIndex).forecastOffsetMinutes
        : 0;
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
        if (kind == QStringLiteral("blend")) {
            if (m_activeSource == QStringLiteral("geomet_ca")) {
                return QStringLiteral("Blended Future Radar: GeoMet + HRDPS 2.5km (+10m..+2h)");
            }
            return QStringLiteral("Blended Future Radar: Optical-Flow + GeoMet NWP (+10m..+2h)");
        }
        if (kind == QStringLiteral("advect")) {
            return QStringLiteral("Projected Radar: Optical-Flow Nowcast (+10m..+60m)");
        }
    }
    if (m_activeSource == QStringLiteral("fmi_fi")) {
        return QStringLiteral("Radar: FMI Finland 1km (5m)");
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
            {QStringLiteral("nwpTileUrlTemplate"), f.nwpTileUrlTemplate},
            {QStringLiteral("nwpNextTileUrlTemplate"), f.nwpNextTileUrlTemplate},
            {QStringLiteral("nwpHourFraction"), f.nwpHourFraction},
            {QStringLiteral("nwpMaxNativeZoom"), f.nwpMaxNativeZoom},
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

    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    if (m_activeSource == QStringLiteral("fmi_fi")) {
        setError({});
        setFrames(MapLayerCatalog::buildFmiFinlandFrames(nowUtc, m_futureRadarEnabled));
        return;
    }
    if (m_activeSource == QStringLiteral("eumetsat_rain")) {
        setError({});
        setFrames(MapLayerCatalog::buildEumetsatRainFrames(nowUtc, m_futureRadarEnabled));
        return;
    }
    if (m_activeSource == QStringLiteral("eumetsat_lightning")) {
        setError({});
        setFrames(MapLayerCatalog::buildEumetsatLightningFrames(nowUtc));
        return;
    }
    if (m_activeSource == QStringLiteral("dwd_eu")) {
        setError({});
        setFrames(MapLayerCatalog::buildDwdEuropeFrames(nowUtc, m_futureRadarEnabled));
        return;
    }
    if (m_activeSource == QStringLiteral("nexrad")) {
        setError({});
        setFrames(MapLayerCatalog::buildIemNexradFrames(nowUtc, m_futureRadarEnabled));
        return;
    }
    if (m_activeSource == QStringLiteral("geomet_ca")) {
        setError({});
        setFrames(MapLayerCatalog::buildGeoMetCanadaFrames(nowUtc, m_futureRadarEnabled));
        return;
    }
    if (m_activeSource == QStringLiteral("owm")) {
        if (m_owmApiKey.isEmpty()) {
            setFrames({});
            setError(QStringLiteral("OpenWeatherMap API key required for OWM map layers. Configure one in Settings."));
            return;
        }
        setError({});
        setFrames(MapLayerCatalog::buildOwmLayerFrames(m_owmLayer, m_owmApiKey, nowUtc));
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
    const QString provider = MapLayerCatalog::sourceDisplayName(m_activeSource);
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
    if (clamped > m_rateLimitSeconds || m_rateLimitSeconds == 0) {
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

    QNetworkReply *reply = m_nam->get(
        HttpUtils::makeRequest(QUrl(QStringLiteral("https://api.rainviewer.com/public/weather-maps.json"))));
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
        const QVector<RadarFrame> frames = MapLayerCatalog::parseRainViewerManifest(
            reply->readAll(), &err, m_futureRadarEnabled);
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

} // namespace PlasmaCast
