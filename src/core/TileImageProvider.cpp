#include "TileImageProvider.h"
#include "MapProjection.h"

#include <QDateTime>
#include <QDir>
#include <QHash>
#include <QImageReader>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QStandardPaths>
#include <QUrl>

namespace PlasmaCast {

namespace {

QMutex &tileCacheMutex()
{
    static QMutex mutex;
    return mutex;
}

QCache<QString, QImage> &tileMemoryCache()
{
    // Store up to 400 decoded 256x256 tiles (~100MB max) for flicker-free radar playback
    static QCache<QString, QImage> cache(400);
    return cache;
}

QHash<QString, qint64> &hostCooldownMap()
{
    static QHash<QString, qint64> cooldowns;
    return cooldowns;
}

bool isHostInCooldown(const QString &host)
{
    QMutexLocker lock(&tileCacheMutex());
    const qint64 until = hostCooldownMap().value(host, 0);
    return until > QDateTime::currentSecsSinceEpoch();
}

void setHostCooldown(const QString &host, qint64 seconds)
{
    QMutexLocker lock(&tileCacheMutex());
    hostCooldownMap().insert(host, QDateTime::currentSecsSinceEpoch() + qMax<qint64>(10, seconds));
}

QImage cropAndScaleIfOverzoomed(const QImage &src, const OverzoomTileSpec &spec)
{
    if (!spec.isOverzoomed || src.isNull()) {
        return src;
    }

    const int sx = qRound(spec.normalizedCropRect.x() * src.width());
    const int sy = qRound(spec.normalizedCropRect.y() * src.height());
    const int sw = qMax(1, qRound(spec.normalizedCropRect.width() * src.width()));
    const int sh = qMax(1, qRound(spec.normalizedCropRect.height() * src.height()));

    const QImage cropped = src.copy(sx, sy, sw, sh);
    return cropped.scaled(256, 256, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

QImage transparentTile()
{
    QImage img(256, 256, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    return img;
}

class TileImageResponse : public QQuickImageResponse {
public:
    TileImageResponse(QNetworkAccessManager *nam,
                      const QString &sourceUrl,
                      const OverzoomTileSpec &spec)
        : m_sourceUrl(sourceUrl)
        , m_spec(spec)
    {
        if (sourceUrl.isEmpty()) {
            m_image = transparentTile();
            QMetaObject::invokeMethod(this, &TileImageResponse::finished, Qt::QueuedConnection);
            return;
        }

        {
            QMutexLocker lock(&tileCacheMutex());
            if (const QImage *cached = tileMemoryCache().object(sourceUrl)) {
                m_image = cropAndScaleIfOverzoomed(*cached, m_spec);
                QMetaObject::invokeMethod(this, &TileImageResponse::finished, Qt::QueuedConnection);
                return;
            }
        }

        const QUrl parsedUrl(sourceUrl);
        const QString host = parsedUrl.host();
        if (isHostInCooldown(host)) {
            m_image = transparentTile();
            QMetaObject::invokeMethod(this, &TileImageResponse::finished, Qt::QueuedConnection);
            return;
        }

        QNetworkRequest req{parsedUrl};
        req.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("PlasmaCast/1.0 (KDE Plasma 6)"));
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::PreferCache);

        // Execute network fetch on the thread owning the QNetworkAccessManager
        QPointer<TileImageResponse> self(this);
        QMetaObject::invokeMethod(
            nam,
            [self, nam, req]() {
                if (!self) {
                    return;
                }
                if (self->m_cancelled) {
                    Q_EMIT self->finished();
                    return;
                }
                QNetworkReply *reply = nam->get(req);
                self->m_reply = reply;
                connect(reply, &QNetworkReply::finished, reply, [self, reply]() {
                    reply->deleteLater();
                    if (!self) {
                        return;
                    }
                    self->m_reply = nullptr;

                    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                    if (httpStatus == 429) {
                        const qint64 retryAfter = reply->rawHeader("Retry-After").toLongLong();
                        const int waitSecs = static_cast<int>(retryAfter > 0 ? retryAfter : 60);
                        const QString host = reply->url().host();
                        setHostCooldown(host, waitSecs);
                        QMetaObject::invokeMethod(
                            TileImageProvider::notifier(),
                            [host, waitSecs]() {
                                Q_EMIT TileImageProvider::notifier()->hostRateLimited(host, waitSecs);
                            },
                            Qt::QueuedConnection);
                    }

                    if (self->m_cancelled || reply->error() != QNetworkReply::NoError) {
                        self->m_image = transparentTile();
                        Q_EMIT self->finished();
                        return;
                    }

                    QImage decoded;
                    if (decoded.loadFromData(reply->readAll())) {
                        {
                            QMutexLocker lock(&tileCacheMutex());
                            tileMemoryCache().insert(self->m_sourceUrl, new QImage(decoded));
                        }
                        self->m_image = cropAndScaleIfOverzoomed(decoded, self->m_spec);
                    } else {
                        self->m_image = transparentTile();
                    }
                    Q_EMIT self->finished();
                });
            },
            Qt::QueuedConnection);
    }

    ~TileImageResponse() override
    {
        if (m_reply) {
            QPointer<QNetworkReply> reply = m_reply;
            QMetaObject::invokeMethod(
                reply,
                [reply]() {
                    if (reply) {
                        reply->abort();
                    }
                },
                Qt::QueuedConnection);
        }
    }

    QQuickTextureFactory *textureFactory() const override
    {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }

    void cancel() override
    {
        m_cancelled = true;
        if (m_reply) {
            QPointer<QNetworkReply> reply = m_reply;
            QMetaObject::invokeMethod(
                reply,
                [reply]() {
                    if (reply) {
                        reply->abort();
                    }
                },
                Qt::QueuedConnection);
        }
    }

private:
    QString m_sourceUrl;
    OverzoomTileSpec m_spec;
    QImage m_image;
    QPointer<QNetworkReply> m_reply;
    bool m_cancelled = false;
};

} // namespace

TileImageProvider::TileImageProvider()
    : m_nam(new QNetworkAccessManager())
    , m_diskCache(new QNetworkDiskCache(m_nam))
{
    const QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
        + QStringLiteral("/plasmacast-tiles");
    QDir().mkpath(cacheDir);
    m_diskCache->setCacheDirectory(cacheDir);
    m_diskCache->setMaximumCacheSize(150 * 1024 * 1024); // 150 MB
    m_nam->setCache(m_diskCache);
}

TileImageProvider::~TileImageProvider()
{
    delete m_nam;
}

void TileImageProvider::clearMemoryCache()
{
    QMutexLocker lock(&tileCacheMutex());
    tileMemoryCache().clear();
    hostCooldownMap().clear();
}

TileEventNotifier *TileImageProvider::notifier()
{
    static TileEventNotifier instance;
    return &instance;
}

QQuickImageResponse *TileImageProvider::requestImageResponse(const QString &id,
                                                             const QSize & /*requestedSize*/)
{
    // Format: "<z>/<x>/<y>/<maxZoom>/<base64urlTemplate>"
    const QStringList parts = id.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.size() < 5) {
        return new TileImageResponse(m_nam, {}, {});
    }

    const int z = parts.at(0).toInt();
    const int x = parts.at(1).toInt();
    const int y = parts.at(2).toInt();
    const int maxNativeZoom = parts.at(3).toInt();
    const QString tpl = QString::fromUtf8(
        QByteArray::fromBase64(parts.at(4).toLatin1(), QByteArray::Base64UrlEncoding));

    if (tpl.isEmpty()) {
        return new TileImageResponse(m_nam, {}, {});
    }

    const OverzoomTileSpec spec = MapProjection::computeOverzoomTile(z, x, y, maxNativeZoom);
    QString resolvedUrl = tpl;
    resolvedUrl.replace(QStringLiteral("{z}"), QString::number(spec.sourceZ));
    resolvedUrl.replace(QStringLiteral("{x}"), QString::number(spec.sourceX));
    resolvedUrl.replace(QStringLiteral("{y}"), QString::number(spec.sourceY));
    resolvedUrl.replace(QStringLiteral("{s}"),
                        QString(QLatin1Char('a' + ((spec.sourceX + spec.sourceY) & 3))));
    if (resolvedUrl.contains(QStringLiteral("{bbox3857}"))) {
        resolvedUrl.replace(QStringLiteral("{bbox3857}"),
                            MapProjection::tileToBbox3857(spec.sourceZ, spec.sourceX, spec.sourceY));
    }

    return new TileImageResponse(m_nam, resolvedUrl, spec);
}

} // namespace PlasmaCast
