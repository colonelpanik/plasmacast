#include "RadarTimelineModel.h"
#include "TileCache.h"

#include <QFile>
#include <QTimeZone>
#include <QtTest/QtTest>

using namespace PlasmaCast;

class TestRadar : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void testRainViewerManifestParsing()
    {
        const QByteArray sample =
            "{"
            "\"version\":\"2.0\","
            "\"host\":\"https://tilecache.rainviewer.com\","
            "\"radar\":{"
            "\"past\":["
            "{\"time\":1765170000,\"path\":\"/v2/radar/1765170000\"},"
            "{\"time\":1765170600,\"path\":\"/v2/radar/1765170600\"}"
            "]}}";

        QString err;
        const auto frames = RadarTimelineModel::parseRainViewerManifest(sample, &err);
        QVERIFY2(err.isEmpty(), qPrintable(err));
        QCOMPARE(frames.size(), 2);
        QCOMPARE(frames.first().maxNativeZoom, 7);
        QCOMPARE(frames.first().tileUrlTemplate,
                 QStringLiteral("https://tilecache.rainviewer.com/v2/radar/1765170000/256/{z}/{x}/{y}/2/1_1.png"));
    }

    void testIemNexradFramesGeneration()
    {
        const QDateTime nowUtc(QDate(2026, 12, 8), QTime(15, 27, 42), QTimeZone::utc());
        const auto frames = RadarTimelineModel::buildIemNexradFrames(nowUtc);
        QCOMPARE(frames.size(), 11);
        QVERIFY(frames.first().tileUrlTemplate.contains(QStringLiteral("-m50m")));
        QVERIFY(!frames.last().tileUrlTemplate.contains(QStringLiteral("-m")));
        QCOMPARE(frames.last().maxNativeZoom, 9);

        // Tier 1 Official Future Radar: HRRR 3 km simulated reflectivity (+15m..+2h)
        const auto withFuture = RadarTimelineModel::buildIemNexradFrames(nowUtc, true);
        QCOMPARE(withFuture.size(), 19);
        QVERIFY(!withFuture.at(10).isForecast);
        QVERIFY(withFuture.at(11).isForecast);
        QCOMPARE(withFuture.at(11).forecastKind, QStringLiteral("model"));
        QCOMPARE(withFuture.at(11).forecastOffsetMinutes, 15);
        QVERIFY(withFuture.at(11).tileUrlTemplate.contains(QStringLiteral("hrrr::REFD-F0015-0")));
        QCOMPARE(withFuture.last().forecastOffsetMinutes, 120);
        QVERIFY(withFuture.last().tileUrlTemplate.contains(QStringLiteral("hrrr::REFD-F0120-0")));
    }

    void testHybridFutureRadarTiers()
    {
        const QDateTime nowUtc(QDate(2026, 12, 11), QTime(8, 22, 0), QTimeZone::utc());

        // Tier 1 Central EU: DWD RV-Product 1 km seamless nowcast
        const auto dwdFuture = RadarTimelineModel::buildDwdEuropeFrames(nowUtc, true);
        QCOMPARE(dwdFuture.size(), 16);
        QVERIFY(!dwdFuture.at(7).isForecast);
        QVERIFY(dwdFuture.at(8).isForecast);
        QCOMPARE(dwdFuture.at(8).forecastKind, QStringLiteral("model"));
        QVERIFY(dwdFuture.at(8).tileUrlTemplate.contains(QStringLiteral("Radar_rv_product_1x1km_ger")));
        QCOMPARE(dwdFuture.last().forecastOffsetMinutes, 120);

        // Tier 2 Optical-Flow fallback: EUMETSAT MTG & GeoMet Canada (+10m..+60m)
        const auto eumFuture = RadarTimelineModel::buildEumetsatRainFrames(nowUtc, true);
        QCOMPARE(eumFuture.size(), 15);
        QVERIFY(!eumFuture.at(8).isForecast);
        QVERIFY(eumFuture.at(9).isForecast);
        QCOMPARE(eumFuture.at(9).forecastKind, QStringLiteral("advect"));
        QCOMPARE(eumFuture.at(9).forecastOffsetMinutes, 10);
        QCOMPARE(eumFuture.last().forecastOffsetMinutes, 60);

        const auto caFuture = RadarTimelineModel::buildGeoMetCanadaFrames(nowUtc, true);
        QCOMPARE(caFuture.size(), 14);
        QVERIFY(caFuture.last().isForecast);
        QCOMPARE(caFuture.last().forecastKind, QStringLiteral("advect"));

        // HRRR cache TTL check
        QCOMPARE(TileCache::ttlSecondsForUrl(
                     QStringLiteral("https://mesonet.agron.iastate.edu/cache/tile.py/1.0.0/hrrr::REFD-F0030-0/6/18/24.png")),
                 15LL * 60);
    }

    void testOwmLayerFrames()
    {
        const QDateTime nowUtc(QDate(2026, 12, 8), QTime(15, 0, 0), QTimeZone::utc());
        const auto frames = RadarTimelineModel::buildOwmLayerFrames(
            QStringLiteral("clouds_new"), QStringLiteral("TESTKEY"), nowUtc);
        QCOMPARE(frames.size(), 1);
        QCOMPARE(frames.first().tileUrlTemplate,
                 QStringLiteral("https://tile.openweathermap.org/map/clouds_new/{z}/{x}/{y}.png?appid=TESTKEY"));
    }

    void testEuropeanAndCanadianProviders()
    {
        const QDateTime nowUtc(QDate(2026, 12, 8), QTime(15, 35, 0), QTimeZone::utc());

        const auto eumRain = RadarTimelineModel::buildEumetsatRainFrames(nowUtc);
        QCOMPARE(eumRain.size(), 9);
        QVERIFY(eumRain.first().tileUrlTemplate.contains(QStringLiteral("mtg_fd:h40b")));
        QVERIFY(eumRain.first().tileUrlTemplate.contains(QStringLiteral("{bbox3857}")));

        const auto eumLi = RadarTimelineModel::buildEumetsatLightningFrames(nowUtc);
        QCOMPARE(eumLi.size(), 10);
        QVERIFY(eumLi.first().tileUrlTemplate.contains(QStringLiteral("mtg_fd:li_afa")));

        const auto dwd = RadarTimelineModel::buildDwdEuropeFrames(nowUtc);
        QCOMPARE(dwd.size(), 8);
        QVERIFY(dwd.first().tileUrlTemplate.contains(QStringLiteral("dwd:Niederschlagsradar")));

        const auto ca = RadarTimelineModel::buildGeoMetCanadaFrames(nowUtc);
        QCOMPARE(ca.size(), 8);
        QVERIFY(ca.first().tileUrlTemplate.contains(QStringLiteral("RADAR_1KM_RRAI")));

        const auto gdpsSnow = RadarTimelineModel::buildGeoMetGdpsFrames(
            QStringLiteral("GDPS_15km_Snow-Accum1h"), nowUtc);
        QCOMPARE(gdpsSnow.size(), 24);
        QVERIFY(gdpsSnow.first().tileUrlTemplate.contains(QStringLiteral("GDPS_15km_Snow-Accum1h")));
        QVERIFY(gdpsSnow.first().tileUrlTemplate.contains(QStringLiteral("TIME=2026-12-08T15:00:00Z")));
        QVERIFY(gdpsSnow.first().tileUrlTemplate.contains(QStringLiteral("WIDTH=256&HEIGHT=256")));

        const auto gdpsPress = RadarTimelineModel::buildGeoMetGdpsFrames(
            QStringLiteral("GDPS_15km_Pressure_MSL"),
            nowUtc,
            {QStringLiteral("GDPS_15km_Pressure_MSL-Contour"), QStringLiteral("GDPS_15km_HighLowPressure_MSL")});
        QCOMPARE(gdpsPress.size(), 24);
        QCOMPARE(gdpsPress.first().extraTileUrlTemplates.size(), 2);
        QVERIFY(gdpsPress.first().tileUrlTemplate.contains(QStringLiteral("WIDTH={width}&HEIGHT={height}")));
        QVERIFY(gdpsPress.first().extraTileUrlTemplates.first().contains(QStringLiteral("GDPS_15km_Pressure_MSL-Contour")));
        QVERIFY(gdpsPress.first().extraTileUrlTemplates.first().contains(QStringLiteral("WIDTH={width}&HEIGHT={height}")));
    }

    void testAutoLocationDetection()
    {
        LocationInfo paris;
        paris.name = QStringLiteral("Paris");
        paris.countryCode = QStringLiteral("FR");
        paris.latitude = 48.8566;
        paris.longitude = 2.3522;
        QCOMPARE(RadarTimelineModel::detectBestFreeSource(paris), QStringLiteral("eumetsat_rain"));

        LocationInfo nyc;
        nyc.name = QStringLiteral("New York");
        nyc.countryCode = QStringLiteral("US");
        nyc.latitude = 40.7143;
        nyc.longitude = -74.0060;
        QCOMPARE(RadarTimelineModel::detectBestFreeSource(nyc), QStringLiteral("nexrad"));

        LocationInfo toronto;
        toronto.name = QStringLiteral("Toronto");
        toronto.countryCode = QStringLiteral("CA");
        toronto.latitude = 43.6532;
        toronto.longitude = -79.3832;
        QCOMPARE(RadarTimelineModel::detectBestFreeSource(toronto), QStringLiteral("geomet_ca"));

        LocationInfo tokyo;
        tokyo.name = QStringLiteral("Tokyo");
        tokyo.countryCode = QStringLiteral("JP");
        tokyo.latitude = 35.6895;
        tokyo.longitude = 139.6917;
        QCOMPARE(RadarTimelineModel::detectBestFreeSource(tokyo), QStringLiteral("rainviewer"));
    }

    void testTileCacheTtlAndPersistence()
    {
        // Per-layer usefulness TTL checks
        QCOMPARE(TileCache::ttlSecondsForUrl(
                     QStringLiteral("https://server.arcgisonline.com/ArcGIS/rest/services/Canvas/World_Dark_Gray_Base/MapServer/tile/6/18/34")),
                 30LL * 24 * 3600);
        QCOMPARE(TileCache::ttlSecondsForUrl(
                     QStringLiteral("https://geo.weather.gc.ca/geomet?LAYERS=GDPS_15km_TotalCloudCover&TIME=2026-12-10T05:00:00Z")),
                 6LL * 3600);
        QCOMPARE(TileCache::ttlSecondsForUrl(
                     QStringLiteral("https://view.eumetsat.int/geoserver/wms?layers=mtg_fd:h40b&time=2026-12-10T05:00:00.000Z")),
                 3LL * 3600);
        QCOMPARE(TileCache::ttlSecondsForUrl(
                     QStringLiteral("https://mesonet.agron.iastate.edu/cache/tile.py/1.0.0/nexrad-n0q-900913/6/18/24.png")),
                 5LL * 60);
        QCOMPARE(TileCache::ttlSecondsForUrl(
                     QStringLiteral("https://tiles.aqicn.org/tiles/usepa-aqi/6/34/18.png")),
                 15LL * 60);

        // Magic byte validation: reject XML/HTML error responses, accept PNG
        const QByteArray fakeXml = "<?xml version=\"1.0\"?><ServiceException>Busy</ServiceException>";
        QVERIFY(!TileCache::looksLikeValidImage(fakeXml));

        QByteArray fakePng("\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR_TEST_DATA", 26);
        QByteArray mime;
        QVERIFY(TileCache::looksLikeValidImage(fakePng, &mime));
        QCOMPARE(mime, QByteArrayLiteral("image/png"));

        // Disk + RAM round-trip
        const QString testUrl = QStringLiteral("https://example.invalid/plasmacast-unit-test-tile.png");
        TileCache::put(testUrl, fakePng, 120);
        TileCache::clearMemoryOnly(); // force disk read
        QByteArray outMime;
        const QByteArray fromDisk = TileCache::get(testUrl, &outMime);
        QCOMPARE(fromDisk, fakePng);
        QCOMPARE(outMime, QByteArrayLiteral("image/png"));
        QFile::remove(TileCache::filePathForUrl(testUrl));
        TileCache::clearMemoryOnly();
    }
};

QTEST_GUILESS_MAIN(TestRadar)
#include "test_radar.moc"
