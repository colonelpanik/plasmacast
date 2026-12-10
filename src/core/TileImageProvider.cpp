#include "TileImageProvider.h"
#include "MapProjection.h"
#include "TileCache.h"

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

QString resolveTemplateUrl(const QString &tpl, int z, int x, int y)
{
    QString resolvedUrl = tpl;
    resolvedUrl.replace(QStringLiteral("{z}"), QString::number(z));
    resolvedUrl.replace(QStringLiteral("{x}"), QString::number(x));
    resolvedUrl.replace(QStringLiteral("{y}"), QString::number(y));
    resolvedUrl.replace(QStringLiteral("{s}"),
                        QString(QLatin1Char('a' + ((x + y) & 3))));
    if (resolvedUrl.contains(QStringLiteral("{bbox3857}"))) {
        resolvedUrl.replace(QStringLiteral("{bbox3857}"),
                            MapProjection::tileToBbox3857(z, x, y));
    }
    return resolvedUrl;
}

QImage findCachedAncestorTile(const QString &tpl, int targetZ, int targetX, int targetY)
{
    for (int ancZ = targetZ - 1; ancZ >= 1; --ancZ) {
        const OverzoomTileSpec ancSpec = MapProjection::computeOverzoomTile(targetZ, targetX, targetY, ancZ);
        const QString ancUrl = resolveTemplateUrl(tpl, ancSpec.sourceZ, ancSpec.sourceX, ancSpec.sourceY);
        const QByteArray bytes = TileCache::get(ancUrl);
        if (!bytes.isEmpty()) {
            QImage img;
            if (img.loadFromData(bytes)) {
                return cropAndScaleIfOverzoomed(img, ancSpec);
            }
        }
    }
    return {};
}

class TileImageResponse : public QQuickImageResponse {
public:
    TileImageResponse(QNetworkAccessManager *nam,
                      const QString &tpl,
                      int reqZ,
                      int reqX,
                      int reqY,
                      const QString &sourceUrl,
                      const OverzoomTileSpec &spec)
        : m_tpl(tpl)
        , m_reqZ(reqZ)
        , m_reqX(reqX)
        , m_reqY(reqY)
        , m_sourceUrl(sourceUrl)
        , m_spec(spec)
    {
        if (sourceUrl.isEmpty()) {
            m_image = transparentTile();
            QMetaObject::invokeMethod(this, &TileImageResponse::finished, Qt::QueuedConnection);
            return;
        }

        // 1. Check decoded QImage RAM cache
        {
            QMutexLocker lock(&tileCacheMutex());
            if (const QImage *cached = tileMemoryCache().object(sourceUrl)) {
                m_image = cropAndScaleIfOverzoomed(*cached, m_spec);
                QMetaObject::invokeMethod(this, &TileImageResponse::finished, Qt::QueuedConnection);
                return;
            }
        }

        // 2. Check shared TTL disk/RAM TileCache (shared with WebMovingMap!)
        {
            const QByteArray diskBytes = TileCache::get(sourceUrl);
            if (!diskBytes.isEmpty()) {
                QImage decoded;
                if (decoded.loadFromData(diskBytes)) {
                    {
                        QMutexLocker lock(&tileCacheMutex());
                        tileMemoryCache().insert(sourceUrl, new QImage(decoded));
                    }
                    m_image = cropAndScaleIfOverzoomed(decoded, m_spec);
                    QMetaObject::invokeMethod(this, &TileImageResponse::finished, Qt::QueuedConnection);
                    return;
                }
            }
        }

        const QUrl parsedUrl(sourceUrl);
        const QString host = parsedUrl.host();
        if (isHostInCooldown(host)) {
            const QImage fallback = findCachedAncestorTile(m_tpl, m_reqZ, m_reqX, m_reqY);
            m_image = fallback.isNull() ? transparentTile() : fallback;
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
                        const QImage fallback = findCachedAncestorTile(self->m_tpl, self->m_reqZ, self->m_reqX, self->m_reqY);
                        self->m_image = fallback.isNull() ? transparentTile() : fallback;
                        Q_EMIT self->finished();
                        return;
                    }

                    const QByteArray rawBytes = reply->readAll();
                    QImage decoded;
                    if (TileCache::looksLikeValidImage(rawBytes) && decoded.loadFromData(rawBytes)) {
                        TileCache::put(self->m_sourceUrl, rawBytes);
                        {
                            QMutexLocker lock(&tileCacheMutex());
                            tileMemoryCache().insert(self->m_sourceUrl, new QImage(decoded));
                        }
                        self->m_image = cropAndScaleIfOverzoomed(decoded, self->m_spec);
                    } else {
                        const QImage fallback = findCachedAncestorTile(self->m_tpl, self->m_reqZ, self->m_reqX, self->m_reqY);
                        self->m_image = fallback.isNull() ? transparentTile() : fallback;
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
    QString m_tpl;
    int m_reqZ = 0;
    int m_reqX = 0;
    int m_reqY = 0;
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
    TileCache::scheduleStartupPrune();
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
    TileCache::clearMemoryOnly();
}

TileEventNotifier *TileImageProvider::notifier()
{
    static TileEventNotifier instance;
    return &instance;
}

QQuickImageResponse *TileImageProvider::requestImageResponse(const QString &id,
                                                             const QSize & /*requestedSize*/)
{
    // Format A (direct full URL, e.g. single-image viewport WMS): "direct/<base64urlFullUrl>"
    // Format B (slippy tile): "<z>/<x>/<y>/<maxZoom>/<base64urlTemplate>"
    const QStringList parts = id.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.size() >= 2 && parts.at(0) == QStringLiteral("direct")) {
        const QString fullUrl = QString::fromUtf8(
            QByteArray::fromBase64(parts.at(1).toLatin1(), QByteArray::Base64UrlEncoding));
        if (fullUrl.isEmpty()
            || (!fullUrl.startsWith(QStringLiteral("https://"))
                && !fullUrl.startsWith(QStringLiteral("http://")))) {
            return new TileImageResponse(m_nam, {}, 0, 0, 0, {}, {});
        }
        OverzoomTileSpec spec;
        spec.isOverzoomed = false;
        return new TileImageResponse(m_nam, {}, 0, 0, 0, fullUrl, spec);
    }

    if (parts.size() < 5) {
        return new TileImageResponse(m_nam, {}, 0, 0, 0, {}, {});
    }

    const int z = parts.at(0).toInt();
    const int x = parts.at(1).toInt();
    const int y = parts.at(2).toInt();
    const int maxNativeZoom = parts.at(3).toInt();
    const QString tpl = QString::fromUtf8(
        QByteArray::fromBase64(parts.at(4).toLatin1(), QByteArray::Base64UrlEncoding));

    if (tpl.isEmpty()) {
        return new TileImageResponse(m_nam, {}, 0, 0, 0, {}, {});
    }

    const OverzoomTileSpec spec = MapProjection::computeOverzoomTile(z, x, y, maxNativeZoom);
    const QString resolvedUrl = resolveTemplateUrl(tpl, spec.sourceZ, spec.sourceX, spec.sourceY);

    return new TileImageResponse(m_nam, tpl, z, x, y, resolvedUrl, spec);
}

} // namespace PlasmaCast
