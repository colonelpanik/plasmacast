add_library(plasmacastcore SHARED)

target_sources(plasmacastcore PRIVATE
    WeatherTypes.h
    WeatherTypes.cpp
    MapProjection.h
    MapProjection.cpp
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

set_source_files_properties(qml/NativeRadarMap.qml PROPERTIES QT_RESOURCE_ALIAS NativeRadarMap.qml)
set_source_files_properties(qml/RadarTimelineBar.qml PROPERTIES QT_RESOURCE_ALIAS RadarTimelineBar.qml)
set_source_files_properties(qml/CitySearchField.qml PROPERTIES QT_RESOURCE_ALIAS CitySearchField.qml)
set_source_files_properties(qml/WeatherMetricTile.qml PROPERTIES QT_RESOURCE_ALIAS WeatherMetricTile.qml)

set(CORE_QML_OUT_DIR "${CMAKE_BINARY_DIR}/qml/org/colonelpanik/plasmacast/core")

qt_add_qml_module(plasmacastcore
    URI org.colonelpanik.plasmacast.core
    VERSION 1.0
    OUTPUT_DIRECTORY "${CORE_QML_OUT_DIR}"
    PLUGIN_TARGET plasmacastcoreplugin
    CLASS_NAME PlasmaCastCorePlugin
    NO_GENERATE_PLUGIN_SOURCE
    QML_FILES
        qml/NativeRadarMap.qml
        qml/RadarTimelineBar.qml
        qml/CitySearchField.qml
        qml/WeatherMetricTile.qml
)

target_sources(plasmacastcoreplugin PRIVATE
    PlasmaCastCorePlugin.cpp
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
