#include "MapLayerCatalog.h"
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
        const auto frames = MapLayerCatalog::parseRainViewerManifest(sample, &err);
        QVERIFY2(err.isEmpty(), qPrintable(err));
        QCOMPARE(frames.size(), 2);
        QCOMPARE(frames.first().maxNativeZoom, 7);
        QCOMPARE(frames.first().tileUrlTemplate,
                 QStringLiteral("https://tilecache.rainviewer.com/v2/radar/1765170000/256/{z}/{x}/{y}/2/1_1.png"));
    }

    void testIemNexradFramesGeneration()
    {
        const QDateTime nowUtc(QDate(2026, 12, 8), QTime(15, 27, 42), QTimeZone::utc());
        const auto frames = MapLayerCatalog::buildIemNexradFrames(nowUtc);
        QCOMPARE(frames.size(), 11);
        QVERIFY(frames.first().tileUrlTemplate.contains(QStringLiteral("-m50m")));
        QVERIFY(!frames.last().tileUrlTemplate.contains(QStringLiteral("-m")));
        QCOMPARE(frames.last().maxNativeZoom, 9);

        // Tier 1 Official Future Radar: HRRR 3 km simulated reflectivity (+15m..+2h)
        const auto withFuture = MapLayerCatalog::buildIemNexradFrames(nowUtc, true);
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
        const auto dwdFuture = MapLayerCatalog::buildDwdEuropeFrames(nowUtc, true);
        QCOMPARE(dwdFuture.size(), 16);
        QVERIFY(!dwdFuture.at(7).isForecast);
        QVERIFY(dwdFuture.at(8).isForecast);
        QCOMPARE(dwdFuture.at(8).forecastKind, QStringLiteral("model"));
        QVERIFY(dwdFuture.at(8).tileUrlTemplate.contains(QStringLiteral("Radar_rv_product_1x1km_ger")));
        QCOMPARE(dwdFuture.last().forecastOffsetMinutes, 120);

        // Tier 2 STEPS-style Blended Nowcast: EUMETSAT MTG, FMI Finland & GeoMet Canada (+10m..+120m)
        const auto eumFuture = MapLayerCatalog::buildEumetsatRainFrames(nowUtc, true);
        QCOMPARE(eumFuture.size(), 18);
        QVERIFY(!eumFuture.at(8).isForecast);
        QVERIFY(eumFuture.at(9).isForecast);
        QCOMPARE(eumFuture.at(9).forecastKind, QStringLiteral("blend"));
        QCOMPARE(eumFuture.at(9).forecastOffsetMinutes, 10);
        QVERIFY(eumFuture.at(9).nwpTileUrlTemplate.contains(QStringLiteral("GDPS_15km_PrecipRate")));
        QVERIFY(eumFuture.at(9).nwpHourFraction >= 0.0 && eumFuture.at(9).nwpHourFraction < 1.0);
        QCOMPARE(eumFuture.last().forecastOffsetMinutes, 120);

        const auto fmiFuture = MapLayerCatalog::buildFmiFinlandFrames(nowUtc, true);
        QCOMPARE(fmiFuture.size(), 19);
        QVERIFY(!fmiFuture.at(9).isForecast);
        QVERIFY(fmiFuture.first().tileUrlTemplate.contains(QStringLiteral("Radar:suomi_dbz_eureffin")));
        QVERIFY(fmiFuture.at(10).isForecast);
        QCOMPARE(fmiFuture.at(10).forecastKind, QStringLiteral("blend"));
        QCOMPARE(fmiFuture.last().forecastOffsetMinutes, 120);

        const auto caFuture = MapLayerCatalog::buildGeoMetCanadaFrames(nowUtc, true);
        QCOMPARE(caFuture.size(), 17);
        QVERIFY(caFuture.last().isForecast);
        QCOMPARE(caFuture.last().forecastKind, QStringLiteral("blend"));
        QVERIFY(caFuture.last().nwpTileUrlTemplate.contains(QStringLiteral("HRDPS.CONTINENTAL_RT")));
        QCOMPARE(caFuture.last().nwpMaxNativeZoom, 8);
        QCOMPARE(caFuture.last().forecastOffsetMinutes, 120);

        // HRRR, FMI, and HRDPS cache TTL checks
        QCOMPARE(TileCache::ttlSecondsForUrl(
                     QStringLiteral("https://mesonet.agron.iastate.edu/cache/tile.py/1.0.0/hrrr::REFD-F0030-0/6/18/24.png")),
                 15LL * 60);
        QCOMPARE(TileCache::ttlSecondsForUrl(
                     QStringLiteral("https://openwms.fmi.fi/geoserver/Radar/wms?layers=Radar:suomi_dbz_eureffin&time=2026-12-12T15:30:00.000Z")),
                 3LL * 3600);
        QCOMPARE(TileCache::ttlSecondsForUrl(
                     QStringLiteral("https://geo.weather.gc.ca/geomet?LAYERS=HRDPS.CONTINENTAL_RT&TIME=2026-12-12T16:00:00Z")),
                 3LL * 3600);
    }

    void testOwmLayerFrames()
    {
        const QDateTime nowUtc(QDate(2026, 12, 8), QTime(15, 0, 0), QTimeZone::utc());
        const auto frames = MapLayerCatalog::buildOwmLayerFrames(
            QStringLiteral("clouds_new"), QStringLiteral("TESTKEY"), nowUtc);
        QCOMPARE(frames.size(), 1);
        QCOMPARE(frames.first().tileUrlTemplate,
                 QStringLiteral("https://tile.openweathermap.org/map/clouds_new/{z}/{x}/{y}.png?appid=TESTKEY"));
    }

    void testEuropeanAndCanadianProviders()
    {
        const QDateTime nowUtc(QDate(2026, 12, 8), QTime(15, 35, 0), QTimeZone::utc());

        const auto eumRain = MapLayerCatalog::buildEumetsatRainFrames(nowUtc);
        QCOMPARE(eumRain.size(), 9);
        QVERIFY(eumRain.first().tileUrlTemplate.contains(QStringLiteral("mtg_fd:h40b")));
        QVERIFY(eumRain.first().tileUrlTemplate.contains(QStringLiteral("{bbox3857}")));

        const auto eumLi = MapLayerCatalog::buildEumetsatLightningFrames(nowUtc);
        QCOMPARE(eumLi.size(), 10);
        QVERIFY(eumLi.first().tileUrlTemplate.contains(QStringLiteral("mtg_fd:li_afa")));

        const auto dwd = MapLayerCatalog::buildDwdEuropeFrames(nowUtc);
        QCOMPARE(dwd.size(), 8);
        QVERIFY(dwd.first().tileUrlTemplate.contains(QStringLiteral("dwd:Niederschlagsradar")));

        const auto ca = MapLayerCatalog::buildGeoMetCanadaFrames(nowUtc);
        QCOMPARE(ca.size(), 8);
        QVERIFY(ca.first().tileUrlTemplate.contains(QStringLiteral("RADAR_1KM_RRAI")));

        const auto gdpsSnow = MapLayerCatalog::buildGeoMetGdpsFrames(
            QStringLiteral("GDPS_15km_Snow-Accum1h"), nowUtc);
        QCOMPARE(gdpsSnow.size(), 24);
        QVERIFY(gdpsSnow.first().tileUrlTemplate.contains(QStringLiteral("GDPS_15km_Snow-Accum1h")));
        QVERIFY(gdpsSnow.first().tileUrlTemplate.contains(QStringLiteral("TIME=2026-12-08T15:00:00Z")));
        QVERIFY(gdpsSnow.first().tileUrlTemplate.contains(QStringLiteral("WIDTH=256&HEIGHT=256")));

        const auto gdpsPress = MapLayerCatalog::buildGeoMetGdpsFrames(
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
        LocationInfo helsinki;
        helsinki.name = QStringLiteral("Helsinki");
        helsinki.countryCode = QStringLiteral("FI");
        helsinki.latitude = 60.1699;
        helsinki.longitude = 24.9384;
        QCOMPARE(MapLayerCatalog::detectBestFreeSource(helsinki), QStringLiteral("fmi_fi"));

        LocationInfo berlin;
        berlin.name = QStringLiteral("Berlin");
        berlin.countryCode = QStringLiteral("DE");
        berlin.latitude = 52.5200;
        berlin.longitude = 13.4050;
        QCOMPARE(MapLayerCatalog::detectBestFreeSource(berlin), QStringLiteral("dwd_eu"));

        LocationInfo paris;
        paris.name = QStringLiteral("Paris");
        paris.countryCode = QStringLiteral("FR");
        paris.latitude = 48.8566;
        paris.longitude = 2.3522;
        QCOMPARE(MapLayerCatalog::detectBestFreeSource(paris), QStringLiteral("eumetsat_rain"));

        LocationInfo nyc;
        nyc.name = QStringLiteral("New York");
        nyc.countryCode = QStringLiteral("US");
        nyc.latitude = 40.7143;
        nyc.longitude = -74.0060;
        QCOMPARE(MapLayerCatalog::detectBestFreeSource(nyc), QStringLiteral("nexrad"));

        LocationInfo toronto;
        toronto.name = QStringLiteral("Toronto");
        toronto.countryCode = QStringLiteral("CA");
        toronto.latitude = 43.6532;
        toronto.longitude = -79.3832;
        QCOMPARE(MapLayerCatalog::detectBestFreeSource(toronto), QStringLiteral("geomet_ca"));

        LocationInfo tokyo;
        tokyo.name = QStringLiteral("Tokyo");
        tokyo.countryCode = QStringLiteral("JP");
        tokyo.latitude = 35.6895;
        tokyo.longitude = 139.6917;
        QCOMPARE(MapLayerCatalog::detectBestFreeSource(tokyo), QStringLiteral("rainviewer"));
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

    void testGeoRegionUnifiedBounds()
    {
        LocationInfo paris;
        paris.countryCode = QStringLiteral("FR");
        paris.latitude = 48.8566;
        paris.longitude = 2.3522;
        QVERIFY(!GeoRegion::isUs(paris));
        QVERIFY(!GeoRegion::isCanada(paris));
        QVERIFY(GeoRegion::isEumetsatDisk(paris));
        QVERIFY(GeoRegion::isEuropeDwd(paris));
        QVERIFY(GeoRegion::isEuropePollen(paris));

        LocationInfo dubai;
        dubai.countryCode = QStringLiteral("AE");
        dubai.latitude = 25.2;
        dubai.longitude = 54.5;
        QVERIFY(GeoRegion::isEumetsatDisk(dubai));
        QVERIFY(!GeoRegion::isEuropeDwd(dubai));
        QVERIFY(!GeoRegion::isEuropePollen(dubai));

        LocationInfo nyc;
        nyc.countryCode = QStringLiteral("US");
        nyc.latitude = 40.71;
        nyc.longitude = -74.01;
        QVERIFY(GeoRegion::isUs(nyc));
        QVERIFY(!GeoRegion::isEumetsatDisk(nyc));

        LocationInfo toronto;
        toronto.countryCode = QStringLiteral("CA");
        toronto.latitude = 43.65;
        toronto.longitude = -79.38;
        QVERIFY(GeoRegion::isCanada(toronto));
        QVERIFY(!GeoRegion::isUs(toronto));
    }

    void testAvailableMapLayersByRegion()
    {
        auto layerIds = [](const QVariantList &layers) {
            QStringList ids;
            for (const QVariant &v : layers) {
                ids.append(v.toMap().value(QStringLiteral("id")).toString());
            }
            return ids;
        };

        LocationInfo nyc;
        nyc.countryCode = QStringLiteral("US");
        nyc.latitude = 40.71;
        nyc.longitude = -74.01;
        const QStringList usLayers = layerIds(MapLayerCatalog::availableMapLayers(nyc));
        QVERIFY(usLayers.contains(QStringLiteral("radar")));
        QVERIFY(usLayers.contains(QStringLiteral("us_alerts")));
        QVERIFY(!usLayers.contains(QStringLiteral("lightning")));
        QVERIFY(!usLayers.contains(QStringLiteral("pollen")));

        LocationInfo paris;
        paris.countryCode = QStringLiteral("FR");
        paris.latitude = 48.86;
        paris.longitude = 2.35;
        const QStringList euLayers = layerIds(MapLayerCatalog::availableMapLayers(paris));
        QVERIFY(euLayers.contains(QStringLiteral("lightning")));
        QVERIFY(euLayers.contains(QStringLiteral("storms")));
        QVERIFY(euLayers.contains(QStringLiteral("fires")));
        QVERIFY(euLayers.contains(QStringLiteral("pollen")));
        QVERIFY(!euLayers.contains(QStringLiteral("us_alerts")));

        LocationInfo tokyo;
        tokyo.countryCode = QStringLiteral("JP");
        tokyo.latitude = 35.69;
        tokyo.longitude = 139.69;
        const QStringList jpLayers = layerIds(MapLayerCatalog::availableMapLayers(tokyo));
        QVERIFY(jpLayers.contains(QStringLiteral("radar")));
        QVERIFY(jpLayers.contains(QStringLiteral("aqi")));
        QVERIFY(jpLayers.contains(QStringLiteral("dust")));
        QVERIFY(!jpLayers.contains(QStringLiteral("us_alerts")));
        QVERIFY(!jpLayers.contains(QStringLiteral("lightning")));
        QVERIFY(!jpLayers.contains(QStringLiteral("pollen")));
    }

    void testLegendSpecsAndActionLabels()
    {
        LocationInfo paris;
        paris.countryCode = QStringLiteral("FR");
        paris.latitude = 48.86;
        paris.longitude = 2.35;

        LocationInfo nyc;
        nyc.countryCode = QStringLiteral("US");
        nyc.latitude = 40.71;
        nyc.longitude = -74.01;

        const QVariantMap tempMetric = MapLayerCatalog::legendSpecForLayer(
            QStringLiteral("temp"), QStringLiteral("eumetsat_rain"), paris, false);
        QCOMPARE(tempMetric.value(QStringLiteral("type")).toString(), QStringLiteral("gradient"));
        QCOMPARE(tempMetric.value(QStringLiteral("unit")).toString(), QStringLiteral("°C"));
        QVERIFY(!tempMetric.value(QStringLiteral("stops")).toList().isEmpty());

        const QVariantMap tempImperial = MapLayerCatalog::legendSpecForLayer(
            QStringLiteral("temp"), QStringLiteral("nexrad"), nyc, true);
        QCOMPARE(tempImperial.value(QStringLiteral("unit")).toString(), QStringLiteral("°F"));

        const QVariantMap usAlerts = MapLayerCatalog::legendSpecForLayer(
            QStringLiteral("us_alerts"), QStringLiteral("nexrad"), nyc, false);
        QCOMPARE(usAlerts.value(QStringLiteral("type")).toString(), QStringLiteral("swatches"));
        QVERIFY(usAlerts.value(QStringLiteral("swatches")).toList().size() >= 4);

        const QVariantMap storms = MapLayerCatalog::legendSpecForLayer(
            QStringLiteral("storms"), QStringLiteral("eumetsat_rain"), paris, false);
        QCOMPARE(storms.value(QStringLiteral("type")).toString(), QStringLiteral("outline"));

        const QVariantMap dustEu = MapLayerCatalog::legendSpecForLayer(
            QStringLiteral("dust"), QStringLiteral("eumetsat_rain"), paris, false);
        const QVariantMap dustUs = MapLayerCatalog::legendSpecForLayer(
            QStringLiteral("dust"), QStringLiteral("nexrad"), nyc, false);
        QCOMPARE(dustEu.value(QStringLiteral("type")).toString(), QStringLiteral("swatches"));
        QCOMPARE(dustUs.value(QStringLiteral("type")).toString(), QStringLiteral("gradient"));

        QCOMPARE(MapLayerCatalog::openActionLabelForLayer(QStringLiteral("radar")),
                 QStringLiteral("Open Live Moving Radar →"));
        QCOMPARE(MapLayerCatalog::openActionLabelForLayer(QStringLiteral("wind")),
                 QStringLiteral("Open Wind Map →"));

        const QVariantList sources = MapLayerCatalog::radarSourceOptions(QStringLiteral("Auto"));
        QVERIFY(sources.size() >= 6);
        QCOMPARE(sources.first().toMap().value(QStringLiteral("id")).toString(), QStringLiteral("auto"));
    }

    void testBundledLayerAndGlyphSvgResources()
    {
        LocationInfo paris;
        paris.countryCode = QStringLiteral("FR");
        paris.latitude = 48.86;
        paris.longitude = 2.35;

        LocationInfo nyc;
        nyc.countryCode = QStringLiteral("US");
        nyc.latitude = 40.71;
        nyc.longitude = -74.01;

        for (const LocationInfo &loc : {paris, nyc}) {
            const QVariantList layers = MapLayerCatalog::availableMapLayers(loc);
            QVERIFY(!layers.isEmpty());
            for (const QVariant &v : layers) {
                const QString iconSrc = v.toMap().value(QStringLiteral("iconSource")).toString();
                QVERIFY2(iconSrc.startsWith(QStringLiteral("qrc:/plasmacast/icons/layer-")),
                         qPrintable(iconSrc));
                const QString qrcPath = iconSrc.mid(3); // ":/plasmacast/icons/..."
                QVERIFY2(QFile::exists(qrcPath), qPrintable(qrcPath));
            }
        }

        for (const QString &glyph : {
                 QStringLiteral(":/plasmacast/icons/glyph-drop.svg"),
                 QStringLiteral(":/plasmacast/icons/glyph-sun.svg"),
                 QStringLiteral(":/plasmacast/icons/glyph-moon.svg"),
                 QStringLiteral(":/plasmacast/icons/glyph-snow.svg"),
             }) {
            QVERIFY2(QFile::exists(glyph), qPrintable(glyph));
        }
    }
};

QTEST_GUILESS_MAIN(TestRadar)
#include "test_radar.moc"
