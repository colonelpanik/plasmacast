#include "MapProjection.h"

#include <QtMath>
#include <algorithm>
#include <cmath>

namespace PlasmaCast {

MapProjection::MapProjection(QObject *parent)
    : QObject(parent)
{
}

double MapProjection::clampLatitude(double lat)
{
    return std::clamp(lat, -kMaxLatitude, kMaxLatitude);
}

double MapProjection::wrapLongitude(double lon)
{
    double wrapped = std::fmod(lon + 180.0, 360.0);
    if (wrapped < 0.0) {
        wrapped += 360.0;
    }
    return wrapped - 180.0;
}

QPointF MapProjection::latLonToWorldPixel(double lat, double lon, double zoom)
{
    const double clampedLat = clampLatitude(lat);
    const double wrappedLon = wrapLongitude(lon);
    const double scale = kTileSize * std::pow(2.0, zoom);

    const double x = ((wrappedLon + 180.0) / 360.0) * scale;
    const double sinLat = std::sin(qDegreesToRadians(clampedLat));
    const double y = (0.5 - std::log((1.0 + sinLat) / (1.0 - sinLat)) / (4.0 * M_PI)) * scale;
    return QPointF(x, y);
}

QPointF MapProjection::worldPixelToLatLon(double px, double py, double zoom)
{
    const double scale = kTileSize * std::pow(2.0, zoom);
    const double lon = wrapLongitude((px / scale) * 360.0 - 180.0);

    const double clampedY = std::clamp(py, 0.0, scale);
    const double n = M_PI - (2.0 * M_PI * clampedY) / scale;
    const double lat = clampLatitude(qRadiansToDegrees(std::atan(std::sinh(n))));
    return QPointF(lat, lon);
}

QVariantMap MapProjection::viewportBounds(double centerLat,
                                          double centerLon,
                                          double zoom,
                                          double widthPx,
                                          double heightPx)
{
    const QPointF centerPx = latLonToWorldPixel(centerLat, centerLon, zoom);
    const QPointF topLeft = worldPixelToLatLon(centerPx.x() - widthPx * 0.5,
                                               centerPx.y() - heightPx * 0.5,
                                               zoom);
    const QPointF bottomRight = worldPixelToLatLon(centerPx.x() + widthPx * 0.5,
                                                   centerPx.y() + heightPx * 0.5,
                                                   zoom);
    return QVariantMap{
        {QStringLiteral("north"), topLeft.x()},
        {QStringLiteral("west"), topLeft.y()},
        {QStringLiteral("south"), bottomRight.x()},
        {QStringLiteral("east"), bottomRight.y()},
    };
}

QVariantList MapProjection::visibleTiles(double centerLat,
                                         double centerLon,
                                         double zoom,
                                         double widthPx,
                                         double heightPx)
{
    QVariantList result;
    if (widthPx <= 0.0 || heightPx <= 0.0) {
        return result;
    }

    const int tileZoom = std::clamp(static_cast<int>(std::floor(zoom)), 1, 18);
    const double zoomScale = std::pow(2.0, zoom - static_cast<double>(tileZoom));
    const double renderedTileSize = kTileSize * zoomScale;
    const int numTiles = 1 << tileZoom;

    const QPointF centerPx = latLonToWorldPixel(centerLat, centerLon, zoom);
    const double leftPx = centerPx.x() - widthPx * 0.5;
    const double topPx = centerPx.y() - heightPx * 0.5;
    const double rightPx = centerPx.x() + widthPx * 0.5;
    const double bottomPx = centerPx.y() + heightPx * 0.5;

    const int minTileX = static_cast<int>(std::floor(leftPx / renderedTileSize)) - 1;
    const int maxTileX = static_cast<int>(std::floor(rightPx / renderedTileSize)) + 1;
    const int minTileY = std::max(0, static_cast<int>(std::floor(topPx / renderedTileSize)) - 1);
    const int maxTileY = std::min(numTiles - 1, static_cast<int>(std::floor(bottomPx / renderedTileSize)) + 1);

    for (int ty = minTileY; ty <= maxTileY; ++ty) {
        for (int tx = minTileX; tx <= maxTileX; ++tx) {
            const int wrappedX = ((tx % numTiles) + numTiles) % numTiles;
            const double screenX = tx * renderedTileSize - leftPx;
            const double screenY = ty * renderedTileSize - topPx;

            QVariantMap tile;
            tile.insert(QStringLiteral("key"),
                        QStringLiteral("%1_%2_%3_%4").arg(tileZoom).arg(tx).arg(ty).arg(wrappedX));
            tile.insert(QStringLiteral("z"), tileZoom);
            tile.insert(QStringLiteral("x"), wrappedX);
            tile.insert(QStringLiteral("y"), ty);
            tile.insert(QStringLiteral("screenX"), screenX);
            tile.insert(QStringLiteral("screenY"), screenY);
            tile.insert(QStringLiteral("tileSize"), renderedTileSize);
            result.append(tile);
        }
    }

    return result;
}

QVariantMap MapProjection::viewportWmsSpec(double centerLat,
                                           double centerLon,
                                           double zoom,
                                           double widthPx,
                                           double heightPx,
                                           int maxDimPx)
{
    if (widthPx <= 0.0 || heightPx <= 0.0) {
        return {};
    }

    constexpr double kOriginShift = 20037508.342789244;
    constexpr double kWorldSpan = 2.0 * kOriginShift;
    const double worldScale = kTileSize * std::pow(2.0, zoom);
    const double mpp = kWorldSpan / worldScale;

    const QPointF centerPx = latLonToWorldPixel(centerLat, centerLon, zoom);
    const double leftPx = centerPx.x() - widthPx * 0.5;
    const double rightPx = centerPx.x() + widthPx * 0.5;
    const double topPx = centerPx.y() - heightPx * 0.5;
    const double bottomPx = centerPx.y() + heightPx * 0.5;

    double minX = -kOriginShift + (leftPx / worldScale) * kWorldSpan;
    double maxX = -kOriginShift + (rightPx / worldScale) * kWorldSpan;
    double maxY = kOriginShift - (topPx / worldScale) * kWorldSpan;
    double minY = kOriginShift - (bottomPx / worldScale) * kWorldSpan;

    minX = std::clamp(minX, -kOriginShift, kOriginShift);
    maxX = std::clamp(maxX, -kOriginShift, kOriginShift);
    minY = std::clamp(minY, -kOriginShift, kOriginShift);
    maxY = std::clamp(maxY, -kOriginShift, kOriginShift);

    if (maxX - minX < 100.0 || maxY - minY < 100.0) {
        return {};
    }

    const double screenX0 = (((minX + kOriginShift) / kWorldSpan) * worldScale) - leftPx;
    const double screenX1 = (((maxX + kOriginShift) / kWorldSpan) * worldScale) - leftPx;
    const double screenY0 = (((kOriginShift - maxY) / kWorldSpan) * worldScale) - topPx;
    const double screenY1 = (((kOriginShift - minY) / kWorldSpan) * worldScale) - topPx;

    const double rawW = (maxX - minX) / mpp;
    const double rawH = (maxY - minY) / mpp;
    const double cap = static_cast<double>(std::max(128, maxDimPx));
    const double fit = std::min(1.0, cap / std::max({1.0, rawW, rawH}));
    const int reqW = std::max(32, static_cast<int>(std::lround(rawW * fit)));
    const int reqH = std::max(32, static_cast<int>(std::lround(rawH * fit)));

    const QString bbox = QStringLiteral("%1,%2,%3,%4")
                             .arg(minX, 0, 'f', 1)
                             .arg(minY, 0, 'f', 1)
                             .arg(maxX, 0, 'f', 1)
                             .arg(maxY, 0, 'f', 1);

    return QVariantMap{
        {QStringLiteral("bbox"), bbox},
        {QStringLiteral("reqWidth"), reqW},
        {QStringLiteral("reqHeight"), reqH},
        {QStringLiteral("screenX"), screenX0},
        {QStringLiteral("screenY"), screenY0},
        {QStringLiteral("screenWidth"), std::max(1.0, screenX1 - screenX0)},
        {QStringLiteral("screenHeight"), std::max(1.0, screenY1 - screenY0)},
    };
}

OverzoomTileSpec MapProjection::computeOverzoomTile(int z, int x, int y, int maxNativeZoom)
{
    OverzoomTileSpec spec;
    if (maxNativeZoom <= 0 || z <= maxNativeZoom) {
        spec.sourceZ = z;
        spec.sourceX = x;
        spec.sourceY = y;
        spec.normalizedCropRect = QRectF(0.0, 0.0, 1.0, 1.0);
        spec.isOverzoomed = false;
        return spec;
    }

    const int delta = z - maxNativeZoom;
    const int divisor = 1 << delta;
    spec.sourceZ = maxNativeZoom;
    spec.sourceX = x >> delta;
    spec.sourceY = y >> delta;

    const int subX = x - (spec.sourceX << delta);
    const int subY = y - (spec.sourceY << delta);
    const double fraction = 1.0 / static_cast<double>(divisor);

    spec.normalizedCropRect = QRectF(subX * fraction, subY * fraction, fraction, fraction);
    spec.isOverzoomed = true;
    return spec;
}

QString MapProjection::tileToBbox3857(int z, int x, int y)
{
    constexpr double kOriginShift = 20037508.342789244;
    const double worldSpan = 2.0 * kOriginShift;
    const double tileSpan = worldSpan / static_cast<double>(1 << std::clamp(z, 0, 22));
    const double minX = -kOriginShift + static_cast<double>(x) * tileSpan;
    const double maxX = minX + tileSpan;
    const double maxY = kOriginShift - static_cast<double>(y) * tileSpan;
    const double minY = maxY - tileSpan;
    return QStringLiteral("%1,%2,%3,%4")
        .arg(minX, 0, 'f', 3)
        .arg(minY, 0, 'f', 3)
        .arg(maxX, 0, 'f', 3)
        .arg(maxY, 0, 'f', 3);
}

} // namespace PlasmaCast
