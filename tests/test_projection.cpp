#include "MapProjection.h"

#include <QtTest/QtTest>
#include <cmath>

using namespace PlasmaCast;

class TestProjection : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void testLatLonRoundTrip()
    {
        const double lat = 40.71427;
        const double lon = -74.00597;
        const double zoom = 7.5;

        const QPointF world = MapProjection::latLonToWorldPixel(lat, lon, zoom);
        const QPointF back = MapProjection::worldPixelToLatLon(world.x(), world.y(), zoom);

        QVERIFY(std::abs(back.x() - lat) < 1e-5);
        QVERIFY(std::abs(back.y() - lon) < 1e-5);
    }

    void testVisibleTilesNonEmpty()
    {
        const QVariantList tiles = MapProjection::visibleTiles(48.8566, 2.3522, 6.0, 800, 600);
        QVERIFY(tiles.size() >= 12);
        for (const QVariant &v : tiles) {
            const QVariantMap m = v.toMap();
            QCOMPARE(m.value(QStringLiteral("z")).toInt(), 6);
            QVERIFY(m.value(QStringLiteral("x")).toInt() >= 0);
            QVERIFY(m.value(QStringLiteral("x")).toInt() < 64);
            QVERIFY(m.value(QStringLiteral("y")).toInt() >= 0);
            QVERIFY(m.value(QStringLiteral("y")).toInt() < 64);
        }
    }

    void testOverzoomRainViewerClamping()
    {
        // Within native zoom -> no overzoom
        const auto nativeSpec = MapProjection::computeOverzoomTile(7, 37, 48, 7);
        QVERIFY(!nativeSpec.isOverzoomed);
        QCOMPARE(nativeSpec.sourceZ, 7);
        QCOMPARE(nativeSpec.sourceX, 37);
        QCOMPARE(nativeSpec.sourceY, 48);
        QCOMPARE(nativeSpec.normalizedCropRect, QRectF(0.0, 0.0, 1.0, 1.0));

        // Zoom 9 -> clamped to zoom 7 (delta = 2 -> 4x4 subgrid)
        // x = 37*4 + 3 = 151, y = 48*4 + 1 = 193
        const auto overSpec = MapProjection::computeOverzoomTile(9, 151, 193, 7);
        QVERIFY(overSpec.isOverzoomed);
        QCOMPARE(overSpec.sourceZ, 7);
        QCOMPARE(overSpec.sourceX, 37);
        QCOMPARE(overSpec.sourceY, 48);
        QVERIFY(qFuzzyCompare(overSpec.normalizedCropRect.x(), 0.75));
        QVERIFY(qFuzzyCompare(overSpec.normalizedCropRect.y(), 0.25));
        QVERIFY(qFuzzyCompare(overSpec.normalizedCropRect.width(), 0.25));
        QVERIFY(qFuzzyCompare(overSpec.normalizedCropRect.height(), 0.25));
    }

    void testTileToBbox3857()
    {
        const QString worldBbox = MapProjection::tileToBbox3857(0, 0, 0);
        const QStringList parts = worldBbox.split(QLatin1Char(','));
        QCOMPARE(parts.size(), 4);
        QVERIFY(parts.at(0).toDouble() < -20037500.0);
        QVERIFY(parts.at(2).toDouble() > 20037500.0);
    }
};

QTEST_GUILESS_MAIN(TestProjection)
#include "test_projection.moc"
