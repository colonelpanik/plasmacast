add_library(plasmacastcore SHARED)

target_sources(plasmacastcore PRIVATE
    HttpUtils.h
    WeatherTypes.h
    WeatherTypes.cpp
    WeatherFormatter.h
    WeatherFormatter.cpp
    MapProjection.h
    MapProjection.cpp
    MapLayerCatalog.h
    MapLayerCatalog.cpp
    SnapshotStore.h
    SnapshotStore.cpp
    AlertService.h
    AlertService.cpp
    AirQualityService.h
    AirQualityService.cpp
    SecretStore.h
    SecretStore.cpp
    AppSettings.h
    AppSettings.cpp
    GeocodingService.h
    GeocodingService.cpp
    OpenMeteoProvider.h
    OpenMeteoProvider.cpp
    OpenWeatherMapProvider.h
    OpenWeatherMapProvider.cpp
    TileCache.h
    TileCache.cpp
    TileImageProvider.h
    TileImageProvider.cpp
    RadarTimelineModel.h
    RadarTimelineModel.cpp
    WeatherModels.h
    WeatherModels.cpp
    WeatherController.h
    WeatherController.cpp
)

set_source_files_properties(qml/ThemeTokens.qml PROPERTIES
    QT_RESOURCE_ALIAS ThemeTokens.qml
    QT_QML_SINGLETON_TYPE TRUE
)
set_source_files_properties(qml/SurfaceCard.qml PROPERTIES QT_RESOURCE_ALIAS SurfaceCard.qml)
set_source_files_properties(qml/MapLegendCard.qml PROPERTIES QT_RESOURCE_ALIAS MapLegendCard.qml)
set_source_files_properties(qml/MapTimelineBar.qml PROPERTIES QT_RESOURCE_ALIAS MapTimelineBar.qml)
set_source_files_properties(qml/AlertsBanner.qml PROPERTIES QT_RESOURCE_ALIAS AlertsBanner.qml)
set_source_files_properties(qml/RadarSourceCombo.qml PROPERTIES QT_RESOURCE_ALIAS RadarSourceCombo.qml)
set_source_files_properties(qml/NativeRadarMap.qml PROPERTIES QT_RESOURCE_ALIAS NativeRadarMap.qml)
set_source_files_properties(qml/RadarTimelineBar.qml PROPERTIES QT_RESOURCE_ALIAS RadarTimelineBar.qml)
set_source_files_properties(qml/CitySearchField.qml PROPERTIES QT_RESOURCE_ALIAS CitySearchField.qml)
set_source_files_properties(qml/WeatherMetricTile.qml PROPERTIES QT_RESOURCE_ALIAS WeatherMetricTile.qml)
set_source_files_properties(qml/HeroAtmosphericBackdrop.qml PROPERTIES QT_RESOURCE_ALIAS HeroAtmosphericBackdrop.qml)
set_source_files_properties(qml/WindCompassMini.qml PROPERTIES QT_RESOURCE_ALIAS WindCompassMini.qml)
set_source_files_properties(qml/ScaleBarMini.qml PROPERTIES QT_RESOURCE_ALIAS ScaleBarMini.qml)
set_source_files_properties(qml/BarometerArcMini.qml PROPERTIES QT_RESOURCE_ALIAS BarometerArcMini.qml)
set_source_files_properties(qml/SolarArcMini.qml PROPERTIES QT_RESOURCE_ALIAS SolarArcMini.qml)
set_source_files_properties(qml/LunarDiscMini.qml PROPERTIES QT_RESOURCE_ALIAS LunarDiscMini.qml)

set(CORE_QML_OUT_DIR "${CMAKE_BINARY_DIR}/qml/org/colonelpanik/plasmacast/core")

qt_add_qml_module(plasmacastcore
    URI org.colonelpanik.plasmacast.core
    VERSION 1.0
    OUTPUT_DIRECTORY "${CORE_QML_OUT_DIR}"
    PLUGIN_TARGET plasmacastcoreplugin
    CLASS_NAME PlasmaCastCorePlugin
    NO_GENERATE_PLUGIN_SOURCE
    QML_FILES
        qml/ThemeTokens.qml
        qml/SurfaceCard.qml
        qml/MapLegendCard.qml
        qml/MapTimelineBar.qml
        qml/AlertsBanner.qml
        qml/RadarSourceCombo.qml
        qml/NativeRadarMap.qml
        qml/RadarTimelineBar.qml
        qml/CitySearchField.qml
        qml/WeatherMetricTile.qml
        qml/HeroAtmosphericBackdrop.qml
        qml/WindCompassMini.qml
        qml/ScaleBarMini.qml
        qml/BarometerArcMini.qml
        qml/SolarArcMini.qml
        qml/LunarDiscMini.qml
)

target_sources(plasmacastcoreplugin PRIVATE
    PlasmaCastCorePlugin.cpp
)

qt_add_resources(plasmacastcore "core_icons"
    PREFIX "/plasmacast/icons"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons"
    FILES
        assets/icons/layer-radar.svg
        assets/icons/layer-satellite.svg
        assets/icons/layer-lightning.svg
        assets/icons/layer-storms.svg
        assets/icons/layer-us-alerts.svg
        assets/icons/layer-wind.svg
        assets/icons/layer-gusts.svg
        assets/icons/layer-temp.svg
        assets/icons/layer-pressure.svg
        assets/icons/layer-clouds.svg
        assets/icons/layer-precip.svg
        assets/icons/layer-snow.svg
        assets/icons/layer-humidity.svg
        assets/icons/layer-uv.svg
        assets/icons/layer-aqi.svg
        assets/icons/layer-dust.svg
        assets/icons/layer-pollen.svg
        assets/icons/layer-fires.svg
        assets/icons/glyph-drop.svg
        assets/icons/glyph-sun.svg
        assets/icons/glyph-moon.svg
        assets/icons/glyph-snow.svg
)

target_link_libraries(plasmacastcore
    PUBLIC
        Qt6::Core
        Qt6::DBus
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::Network
        KF6::CoreAddons
        KF6::ConfigCore
        KF6::I18n
        KF6::Wallet
)

target_include_directories(plasmacastcore
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

set_target_properties(plasmacastcore PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION 1
    CXX_VISIBILITY_PRESET default
    VISIBILITY_INLINES_HIDDEN OFF
)

set_target_properties(plasmacastcoreplugin PROPERTIES
    PREFIX "lib"
)

install(TARGETS plasmacastcore
    LIBRARY DESTINATION ${KDE_INSTALL_LIBDIR}
)

install(TARGETS plasmacastcoreplugin
    LIBRARY DESTINATION ${KDE_INSTALL_QMLDIR}/org/colonelpanik/plasmacast/core
)

install(FILES
    "${CORE_QML_OUT_DIR}/qmldir"
    "${CORE_QML_OUT_DIR}/plasmacastcore.qmltypes"
    DESTINATION ${KDE_INSTALL_QMLDIR}/org/colonelpanik/plasmacast/core
)
