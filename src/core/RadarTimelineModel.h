#pragma once

#include "WeatherTypes.h"

#include <QAbstractListModel>
#include <QDateTime>
#include <QPointer>
#include <QTimer>
#include <QVariantList>
#include <QVector>
#include <QtQml/qqmlregistration.h>

class QNetworkAccessManager;
class QNetworkReply;

namespace PlasmaCast {

struct RadarFrame {
    QDateTime timestampUtc;
    QString label;
    QString tileUrlTemplate;
    QStringList extraTileUrlTemplates;
    int maxNativeZoom = 7;
    QString source;
    bool isForecast = false;
    QString forecastKind; // "" (observed) | "model" (Tier 1 HRRR/DWD RV) | "advect" (Tier 2 optical-flow)
    int forecastOffsetMinutes = 0;
};

class RadarTimelineModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by WeatherController")
    Q_PROPERTY(int count READ rowCount NOTIFY framesChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentFrameChanged)
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)
    Q_PROPERTY(QString activeSource READ activeSource WRITE setActiveSource NOTIFY sourceChanged)
    Q_PROPERTY(QString owmLayer READ owmLayer WRITE setOwmLayer NOTIFY sourceChanged)
    Q_PROPERTY(double opacity READ opacity WRITE setOpacity NOTIFY opacityChanged)
    Q_PROPERTY(int playbackIntervalMs READ playbackIntervalMs WRITE setPlaybackIntervalMs NOTIFY playbackIntervalChanged)
    Q_PROPERTY(QString currentTileUrlTemplate READ currentTileUrlTemplate NOTIFY currentFrameChanged)
    Q_PROPERTY(int currentMaxNativeZoom READ currentMaxNativeZoom NOTIFY currentFrameChanged)
    Q_PROPERTY(QString currentTimestampLabel READ currentTimestampLabel NOTIFY currentFrameChanged)
    Q_PROPERTY(bool currentIsForecast READ currentIsForecast NOTIFY currentFrameChanged)
    Q_PROPERTY(QString currentForecastKind READ currentForecastKind NOTIFY currentFrameChanged)
    Q_PROPERTY(int currentForecastOffsetMinutes READ currentForecastOffsetMinutes NOTIFY currentFrameChanged)
    Q_PROPERTY(int nowIndex READ nowIndex NOTIFY framesChanged)
    Q_PROPERTY(bool hasForecastFrames READ hasForecastFrames NOTIFY framesChanged)
    Q_PROPERTY(bool futureRadarEnabled READ futureRadarEnabled WRITE setFutureRadarEnabled NOTIFY futureRadarEnabledChanged)
    Q_PROPERTY(QString attribution READ attribution NOTIFY attributionChanged)
    Q_PROPERTY(QVariantList framesAsVariant READ framesAsVariant NOTIFY framesChanged)
    Q_PROPERTY(bool rateLimited READ rateLimited NOTIFY rateLimitChanged)
    Q_PROPERTY(int rateLimitSecondsRemaining READ rateLimitSecondsRemaining NOTIFY rateLimitChanged)
    Q_PROPERTY(QString rateLimitMessage READ rateLimitMessage NOTIFY rateLimitChanged)

public:
    enum Roles {
        TimestampRole = Qt::UserRole + 1,
        LabelRole,
        TileUrlTemplateRole,
        MaxNativeZoomRole,
        SourceRole,
        IsForecastRole,
        ForecastKindRole,
        ForecastOffsetMinutesRole,
    };

    explicit RadarTimelineModel(QNetworkAccessManager *nam, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);

    bool playing() const { return m_playing; }
    void setPlaying(bool playing);

    bool loading() const { return m_loading; }
    QString errorString() const { return m_errorString; }

    QString activeSource() const { return m_activeSource; }
    void setActiveSource(const QString &source);

    QString owmLayer() const { return m_owmLayer; }
    void setOwmLayer(const QString &layer);

    void setOwmApiKey(const QString &apiKey);

    double opacity() const { return m_opacity; }
    void setOpacity(double opacity);

    int playbackIntervalMs() const { return m_playbackIntervalMs; }
    void setPlaybackIntervalMs(int ms);

    QString currentTileUrlTemplate() const;
    int currentMaxNativeZoom() const;
    QString currentTimestampLabel() const;
    bool currentIsForecast() const;
    QString currentForecastKind() const;
    int currentForecastOffsetMinutes() const;
    int nowIndex() const { return m_nowIndex; }
    bool hasForecastFrames() const;
    bool futureRadarEnabled() const { return m_futureRadarEnabled; }
    void setFutureRadarEnabled(bool enabled);
    QString attribution() const;
    QVariantList framesAsVariant() const;
    bool rateLimited() const { return m_rateLimitSeconds > 0; }
    int rateLimitSecondsRemaining() const { return m_rateLimitSeconds; }
    QString rateLimitMessage() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void togglePlayback();
    Q_INVOKABLE void stepForward();
    Q_INVOKABLE void stepBackward();
    Q_INVOKABLE void notifyRateLimited(int retryAfterSeconds = 60);
    Q_INVOKABLE void clearRateLimit();

    static QVector<RadarFrame> parseRainViewerManifest(const QByteArray &data,
                                                       QString *errorOut = nullptr,
                                                       bool includeFuture = false);
    static QVector<RadarFrame> buildIemNexradFrames(const QDateTime &nowUtc, bool includeFuture = false);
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
    static void appendOpticalFlowForecastFrames(QVector<RadarFrame> &frames, int stepMinutes = 10, int count = 6);
    static QVector<RadarFrame> buildGeoMetGdpsFrames(const QString &wmsLayer,
                                                     const QDateTime &nowUtc,
                                                     const QStringList &extraWmsLayers = {});
    static QVector<RadarFrame> buildOwmLayerFrames(const QString &layer,
                                                   const QString &apiKey,
                                                   const QDateTime &nowUtc);

    static QString detectBestFreeSource(const LocationInfo &location);
    static QString sourceDisplayName(const QString &sourceId);

Q_SIGNALS:
    void framesChanged();
    void currentFrameChanged();
    void playingChanged();
    void loadingChanged();
    void errorChanged();
    void sourceChanged();
    void attributionChanged();
    void futureRadarEnabledChanged();
    void opacityChanged();
    void playbackIntervalChanged();
    void rateLimitChanged();

private Q_SLOTS:
    void onPlaybackTick();
    void onRateLimitTick();

private:
    void fetchRainViewer();
    void setFrames(const QVector<RadarFrame> &frames);
    void setError(const QString &err);

    QNetworkAccessManager *m_nam = nullptr;
    QPointer<QNetworkReply> m_activeReply;
    QTimer m_playbackTimer;
    QTimer m_rateLimitTimer;

    QVector<RadarFrame> m_frames;
    int m_currentIndex = 0;
    int m_nowIndex = 0;
    bool m_futureRadarEnabled = true;
    bool m_playing = false;
    bool m_loading = false;
    int m_rateLimitSeconds = 0;
    QString m_errorString;
    QString m_activeSource = QStringLiteral("rainviewer");
    QString m_owmLayer = QStringLiteral("precipitation_new");
    QString m_owmApiKey;
    double m_opacity = 0.72;
    int m_playbackIntervalMs = 550;
};

} // namespace PlasmaCast
