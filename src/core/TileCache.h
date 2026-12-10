#pragma once

#include <QByteArray>
#include <QString>

namespace PlasmaCast {

class TileCache {
public:
    // Computes cache lifetime (in seconds) based on the meteorological usefulness window of the tile URL.
    static qint64 ttlSecondsForUrl(const QString &url);

    // Validates that raw bytes are a real raster image (PNG/JPEG/GIF/WebP), not an HTML/XML error page.
    static bool looksLikeValidImage(const QByteArray &bytes, QByteArray *mimeOut = nullptr);

    // Returns cached raw image bytes if present (RAM or disk) and not yet expired; empty on miss/expiry.
    static QByteArray get(const QString &url, QByteArray *mimeOut = nullptr);

    // Stores valid image bytes into RAM + persistent disk cache with per-layer TTL expiration.
    static void put(const QString &url, const QByteArray &bytes, qint64 ttlOverrideSeconds = -1);

    // Removes expired tiles and enforces disk budget (default 300 MB) in a background sweep.
    static void scheduleStartupPrune(qint64 maxBytes = 300LL * 1024 * 1024);
    static void pruneExpiredAndEnforceLimit(qint64 maxBytes = 300LL * 1024 * 1024);

    // Clears RAM and disk tile caches (used by Settings -> Clear Cache).
    static void clearAll();
    static void clearMemoryOnly();

    static QString cacheDirectoryPath();
    static QString filePathForUrl(const QString &url);
};

} // namespace PlasmaCast
