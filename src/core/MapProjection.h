#pragma once

#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace PlasmaCast {

struct OverzoomTileSpec {
    int sourceZ = 0;
    int sourceX = 0;
    int sourceY = 0;
    QRectF normalizedCropRect{0.0, 0.0, 1.0, 1.0};
    bool isOverzoomed = false;
};

class MapProjection : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit MapProjection(QObject *parent = nullptr);

    static constexpr double kMaxLatitude = 85.05112878;
    static constexpr double kTileSize = 256.0;

    Q_INVOKABLE static double clampLatitude(double lat);
    Q_INVOKABLE static double wrapLongitude(double lon);

    Q_INVOKABLE static QPointF latLonToWorldPixel(double lat, double lon, double zoom);
    Q_INVOKABLE static QPointF worldPixelToLatLon(double px, double py, double zoom);

    Q_INVOKABLE static QVariantMap viewportBounds(double centerLat,
                                                  double centerLon,
                                                  double zoom,
                                                  double widthPx,
                                                  double heightPx);

    Q_INVOKABLE static QVariantList visibleTiles(double centerLat,
                                                 double centerLon,
                                                 double zoom,
                                                 double widthPx,
                                                 double heightPx);

    Q_INVOKABLE static QVariantMap viewportWmsSpec(double centerLat,
                                                   double centerLon,
                                                   double zoom,
                                                   double widthPx,
                                                   double heightPx,
                                                   int maxDimPx = 1024);

    static OverzoomTileSpec computeOverzoomTile(int z, int x, int y, int maxNativeZoom);
    static QString tileToBbox3857(int z, int x, int y);
};

} // namespace PlasmaCast
