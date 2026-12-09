cmake_minimum_required(VERSION 3.24)
project(plasmacast VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(QT_MIN_VERSION "6.6.0")
set(KF6_MIN_VERSION "6.0.0")

find_package(ECM ${KF6_MIN_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs6)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMFindQmlModule)
include(FeatureSummary)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS
    Core
    DBus
    Gui
    Qml
    Quick
    QuickControls2
    Network
    WebEngineQuick
    WebChannel
)

if(COMMAND qt_policy)
    qt_policy(SET QTP0001 NEW)
    qt_policy(SET QTP0004 NEW)
endif()

find_package(KF6 ${KF6_MIN_VERSION} REQUIRED COMPONENTS
    CoreAddons
    Config
    I18n
    Kirigami
    IconThemes
    Wallet
    DBusAddons
    Package
)

find_package(Plasma REQUIRED)

if(BUILD_TESTING)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)
    enable_testing()
endif()

add_subdirectory(src/core)
add_subdirectory(src/app)
add_subdirectory(src/plasmoid)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)

# Native package generation (e.g., `cpack -G DEB` or `cpack -G RPM` from build/)
set(CPACK_PACKAGE_NAME "plasmacast")
set(CPACK_PACKAGE_VENDOR "colonelpanik")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY
    "Native KDE Plasma 6 weather app and panel widget with animated radar, satellite, and forecast maps")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/colonelpanik/plasmacast")
set(CPACK_PACKAGE_CONTACT "colonelpanik <https://github.com/colonelpanik/plasmacast>")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_SOURCE_DIR}/README.md")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_DEBIAN_PACKAGE_SECTION "kde")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS
    "qml6-module-org-kde-quickcharts, qml6-module-qtwebengine, qml6-module-qtwebchannel")
set(CPACK_RPM_PACKAGE_LICENSE "GPL-3.0-or-later")
set(CPACK_RPM_PACKAGE_GROUP "Applications/Internet")
include(CPack)
