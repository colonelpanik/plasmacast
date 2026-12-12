#include "TileCache.h"

#include <QCache>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThreadPool>
#include <QVector>
#include <algorithm>
#include <atomic>

namespace PlasmaCast {

namespace {

constexpr char kMagic[4] = {'P', 'C', 'T', '1'};
constexpr qint64 kHeaderSize = 12; // 4 bytes magic + 8 bytes int64 expiresAt (big-endian)

struct RamTileEntry {
    QByteArray bytes;
    QByteArray mime;
    qint64 expiresAtSecs = 0;
};

QMutex &ramMutex()
{
    static QMutex mutex;
    return mutex;
}

QCache<QString, RamTileEntry> &ramCache()
{
    // Keep up to 1200 compressed PNG/JPEG tiles in RAM (~25-45 MB typical) for 0ms playback & zoom
    static QCache<QString, RamTileEntry> cache(1200);
    return cache;
}

} // namespace

qint64 TileCache::ttlSecondsForUrl(const QString &url)
{
    const QString low = url.toLower();

    // 1. Static basemaps (Esri / OpenStreetMap): 30 days
    if (low.contains(QStringLiteral("arcgisonline.com"))
        || low.contains(QStringLiteral("tile.openstreetmap.org"))) {
        return 30LL * 24 * 3600;
    }

    // 2. Timestamped MSC GeoMet forecast tiles: GDPS 15km (6h), HRDPS 2.5km (3h)
    if (low.contains(QStringLiteral("geo.weather.gc.ca"))) {
        if (low.contains(QStringLiteral("gdps_15km_"))) {
            return 6LL * 3600;
        }
        if (low.contains(QStringLiteral("hrdps"))) {
            return 3LL * 3600;
        }
    }

    // 3. Timestamped historical radar / satellite / lightning / dust / storms / fires: 3 hours
    //    Once published for a fixed TIME=, these slices never mutate until they roll off the timeline.
    if (low.contains(QStringLiteral("view.eumetsat.int"))
        || low.contains(QStringLiteral("maps.dwd.de"))
        || low.contains(QStringLiteral("openwms.fmi.fi"))
        || low.contains(QStringLiteral("tilecache.rainviewer.com"))
        || (low.contains(QStringLiteral("geo.weather.gc.ca")) && low.contains(QStringLiteral("radar_1km_")))) {
        return 3LL * 3600;
    }

    // NASA GIBS: timestamped GOES/Himawari slices (3 hours) vs rolling MODIS "default/default" (15 min)
    if (low.contains(QStringLiteral("gibs.earthdata.nasa.gov"))) {
        if (low.contains(QStringLiteral("/default/default/"))) {
            return 15LL * 60;
        }
        return 3LL * 3600;
    }

    // IEM NEXRAD: historical -mXXm frames (3 hours), HRRR future reflectivity (15 min), rolling latest (5 min)
    if (low.contains(QStringLiteral("mesonet.agron.iastate.edu"))) {
        if (low.contains(QStringLiteral("-m"))) {
            return 3LL * 3600;
        }
        if (low.contains(QStringLiteral("hrrr::refd"))) {
            return 15LL * 60;
        }
        return 5LL * 60;
    }

    // 4. Live non-timestamped overlays (WAQI AQI, NOAA NWS Alerts, OWM): 15 minutes
    if (low.contains(QStringLiteral("tiles.aqicn.org"))
        || low.contains(QStringLiteral("mapservices.weather.noaa.gov"))
        || low.contains(QStringLiteral("tile.openweathermap.org"))) {
        return 15LL * 60;
    }

    return 15LL * 60;
}

bool TileCache::looksLikeValidImage(const QByteArray &bytes, QByteArray *mimeOut)
{
    if (bytes.size() < 12) {
        return false;
    }
    const auto *d = reinterpret_cast<const unsigned char *>(bytes.constData());
    // PNG: 89 50 4E 47 0D 0A 1A 0A
    if (d[0] == 0x89 && d[1] == 0x50 && d[2] == 0x4E && d[3] == 0x47) {
        if (mimeOut) *mimeOut = QByteArrayLiteral("image/png");
        return true;
    }
    // JPEG: FF D8 FF
    if (d[0] == 0xFF && d[1] == 0xD8 && d[2] == 0xFF) {
        if (mimeOut) *mimeOut = QByteArrayLiteral("image/jpeg");
        return true;
    }
    // GIF: GIF8
    if (d[0] == 'G' && d[1] == 'I' && d[2] == 'F' && d[3] == '8') {
        if (mimeOut) *mimeOut = QByteArrayLiteral("image/gif");
        return true;
    }
    // WebP: RIFF....WEBP
    if (d[0] == 'R' && d[1] == 'I' && d[2] == 'F' && d[3] == 'F'
        && d[8] == 'W' && d[9] == 'E' && d[10] == 'B' && d[11] == 'P') {
        if (mimeOut) *mimeOut = QByteArrayLiteral("image/webp");
        return true;
    }
    return false;
}

QString TileCache::cacheDirectoryPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
        + QStringLiteral("/plasmacast/tiles");
}

QString TileCache::filePathForUrl(const QString &url)
{
    const QByteArray hex = QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha256).toHex();
    const QString hexStr = QString::fromLatin1(hex);
    return cacheDirectoryPath() + QLatin1Char('/') + hexStr.left(2) + QLatin1Char('/')
        + hexStr + QStringLiteral(".tile");
}

QByteArray TileCache::get(const QString &url, QByteArray *mimeOut)
{
    if (url.isEmpty()) {
        return {};
    }
    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();

    // 1. Fast RAM lookup
    {
        QMutexLocker lock(&ramMutex());
        if (const RamTileEntry *hit = ramCache().object(url)) {
            if (hit->expiresAtSecs > nowSecs) {
                if (mimeOut) *mimeOut = hit->mime;
                return hit->bytes;
            }
            ramCache().remove(url);
        }
    }

    // 2. Persistent disk lookup with TTL enforcement
    const QString path = filePathForUrl(url);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray raw = f.readAll();
    f.close();

    if (raw.size() <= kHeaderSize || memcmp(raw.constData(), kMagic, 4) != 0) {
        QFile::remove(path);
        return {};
    }

    qint64 expiresAt = 0;
    {
        QDataStream ds(raw.mid(4, 8));
        ds.setByteOrder(QDataStream::BigEndian);
        ds >> expiresAt;
    }
    if (expiresAt <= nowSecs) {
        QFile::remove(path);
        return {};
    }

    const QByteArray payload = raw.mid(kHeaderSize);
    QByteArray mime;
    if (!looksLikeValidImage(payload, &mime)) {
        QFile::remove(path);
        return {};
    }

    {
        QMutexLocker lock(&ramMutex());
        auto *entry = new RamTileEntry{payload, mime, expiresAt};
        ramCache().insert(url, entry);
    }

    if (mimeOut) *mimeOut = mime;
    return payload;
}

void TileCache::put(const QString &url, const QByteArray &bytes, qint64 ttlOverrideSeconds)
{
    QByteArray mime;
    if (url.isEmpty() || !looksLikeValidImage(bytes, &mime)) {
        return;
    }
    const qint64 ttl = (ttlOverrideSeconds > 0) ? ttlOverrideSeconds : ttlSecondsForUrl(url);
    const qint64 expiresAt = QDateTime::currentSecsSinceEpoch() + ttl;

    {
        QMutexLocker lock(&ramMutex());
        auto *entry = new RamTileEntry{bytes, mime, expiresAt};
        ramCache().insert(url, entry);
    }

    const QString path = filePathForUrl(url);
    const QFileInfo fi(path);
    QDir().mkpath(fi.absolutePath());

    QByteArray header(kHeaderSize, '\0');
    memcpy(header.data(), kMagic, 4);
    {
        QByteArray tsBuf;
        QDataStream ds(&tsBuf, QIODevice::WriteOnly);
        ds.setByteOrder(QDataStream::BigEndian);
        ds << expiresAt;
        memcpy(header.data() + 4, tsBuf.constData(), 8);
    }

    QSaveFile sf(path);
    if (sf.open(QIODevice::WriteOnly)) {
        sf.write(header);
        sf.write(bytes);
        sf.commit();
    }
}

void TileCache::scheduleStartupPrune(qint64 maxBytes)
{
    static std::atomic_bool scheduled{false};
    if (scheduled.exchange(true)) {
        return;
    }
    QThreadPool::globalInstance()->start([maxBytes]() {
        pruneExpiredAndEnforceLimit(maxBytes);
    });
}

void TileCache::pruneExpiredAndEnforceLimit(qint64 maxBytes)
{
    const QString dirPath = cacheDirectoryPath();
    if (!QDir(dirPath).exists()) {
        return;
    }

    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
    struct LiveFile {
        QString path;
        qint64 size = 0;
        qint64 mtimeSecs = 0;
    };
    QVector<LiveFile> liveFiles;
    qint64 totalBytes = 0;

    QDirIterator it(dirPath, {QStringLiteral("*.tile")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        QFile f(path);
        bool expired = true;
        if (f.open(QIODevice::ReadOnly)) {
            const QByteArray hdr = f.read(kHeaderSize);
            f.close();
            if (hdr.size() == kHeaderSize && memcmp(hdr.constData(), kMagic, 4) == 0) {
                qint64 expiresAt = 0;
                QDataStream ds(hdr.mid(4, 8));
                ds.setByteOrder(QDataStream::BigEndian);
                ds >> expiresAt;
                if (expiresAt > nowSecs) {
                    expired = false;
                }
            }
        }
        if (expired) {
            QFile::remove(path);
        } else {
            const QFileInfo fi(path);
            const qint64 sz = fi.size();
            totalBytes += sz;
            liveFiles.append(LiveFile{path, sz, fi.lastModified().toSecsSinceEpoch()});
        }
    }

    if (totalBytes > maxBytes) {
        std::sort(liveFiles.begin(), liveFiles.end(), [](const LiveFile &a, const LiveFile &b) {
            return a.mtimeSecs < b.mtimeSecs;
        });
        const qint64 targetBytes = static_cast<qint64>(maxBytes * 0.85);
        for (const LiveFile &lf : liveFiles) {
            if (totalBytes <= targetBytes) {
                break;
            }
            if (QFile::remove(lf.path)) {
                totalBytes -= lf.size;
            }
        }
    }
}

void TileCache::clearAll()
{
    clearMemoryOnly();
    QDir(cacheDirectoryPath()).removeRecursively();
}

void TileCache::clearMemoryOnly()
{
    QMutexLocker lock(&ramMutex());
    ramCache().clear();
}

} // namespace PlasmaCast
