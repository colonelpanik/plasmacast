add_executable(plasmacast
    main.cpp
)

set_source_files_properties(qml/Main.qml PROPERTIES QT_RESOURCE_ALIAS Main.qml)
set_source_files_properties(qml/DashboardPage.qml PROPERTIES QT_RESOURCE_ALIAS DashboardPage.qml)
set_source_files_properties(qml/MovingMapsPage.qml PROPERTIES QT_RESOURCE_ALIAS MovingMapsPage.qml)
set_source_files_properties(qml/WebMovingMap.qml PROPERTIES QT_RESOURCE_ALIAS WebMovingMap.qml)
set_source_files_properties(qml/CitiesPage.qml PROPERTIES QT_RESOURCE_ALIAS CitiesPage.qml)
set_source_files_properties(qml/SettingsPage.qml PROPERTIES QT_RESOURCE_ALIAS SettingsPage.qml)
set_source_files_properties(qml/WeatherTrendChart.qml PROPERTIES QT_RESOURCE_ALIAS WeatherTrendChart.qml)

qt_add_qml_module(plasmacast
    URI org.colonelpanik.plasmacast.app
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/DashboardPage.qml
        qml/MovingMapsPage.qml
        qml/WebMovingMap.qml
        qml/CitiesPage.qml
        qml/SettingsPage.qml
        qml/WeatherTrendChart.qml
)

qt_add_resources(plasmacast "map_assets"
    PREFIX "/plasmacast/map"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets/map"
    FILES
        assets/map/moving_map.html
        assets/map/moving_map.js
)

target_compile_definitions(plasmacast
    PRIVATE
        PLASMACAST_INSTALL_QMLDIR="${KDE_INSTALL_FULL_QMLDIR}"
)

target_link_libraries(plasmacast
    PRIVATE
        plasmacastcore
        Qt6::Core
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::WebEngineQuick
        Qt6::WebChannel
        KF6::CoreAddons
        KF6::I18n
        KF6::IconThemes
        KF6::Kirigami
        KF6::DBusAddons
)

install(TARGETS plasmacast
    RUNTIME DESTINATION ${KDE_INSTALL_BINDIR}
)

install(FILES org.colonelpanik.plasmacast.desktop
    DESTINATION ${KDE_INSTALL_APPDIR}
)
