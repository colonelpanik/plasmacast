import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

Kirigami.ApplicationWindow {
    id: root

    title: weatherController.activeLocation && weatherController.activeLocation.name !== ""
        ? weatherController.activeLocation.name
        : ""
    width: 1120
    height: 760
    minimumWidth: 720
    minimumHeight: 540

    WeatherController {
        id: weatherController
    }

    property string currentPageId: "dashboard"
    property int currentPageIndex: 0

    function navigateTo(pageId) {
        const target = pageId || "dashboard"
        if (target === "maps") {
            currentPageId = "maps"
            currentPageIndex = 1
        } else if (target === "cities") {
            currentPageId = "cities"
            currentPageIndex = 2
        } else if (target === "settings") {
            currentPageId = "settings"
            currentPageIndex = 3
        } else {
            currentPageId = "dashboard"
            currentPageIndex = 0
        }
    }

    Timer {
        id: autoplayTimer
        interval: 2800
        repeat: false
        onTriggered: {
            if (root.currentPageId === "maps" && weatherController.radarModel) {
                weatherController.radarModel.playing = true
            }
        }
    }

    Connections {
        target: appNavBridge
        function onNavigateRequested(page, layer, autoplay) {
            root.navigateTo(page)
            if (layer && layer !== "") {
                mapsPage.selectLayerById(layer, false)
            }
            if (autoplay) {
                autoplayTimer.restart()
            }
        }
    }

    Component.onCompleted: {
        navigateTo(appNavBridge ? appNavBridge.initialPage : "dashboard")
        if (appNavBridge && appNavBridge.initialLayer !== "") {
            mapsPage.selectLayerById(appNavBridge.initialLayer, false)
        }
        if (appNavBridge && appNavBridge.initialAutoplay) {
            autoplayTimer.restart()
        }
    }

    globalDrawer: Kirigami.GlobalDrawer {
        title: "PlasmaCast"
        titleIcon: "weather-few-clouds"
        isMenu: false
        modal: !root.wideScreen
        collapsible: true

        header: ColumnLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing

            QQC2.Label {
                text: "Active City"
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                opacity: 0.7
            }

            QQC2.ComboBox {
                Layout.fillWidth: true
                model: weatherController.savedLocations
                textRole: "displayName"
                currentIndex: weatherController.settings.activeLocationIndex
                onActivated: (idx) => weatherController.selectLocation(idx)
            }
        }

        actions: [
            Kirigami.Action {
                text: "Forecast Dashboard"
                icon.name: "weather-few-clouds"
                checked: root.currentPageId === "dashboard"
                shortcut: "Ctrl+1"
                onTriggered: root.navigateTo("dashboard")
            },
            Kirigami.Action {
                text: "Moving Maps & Radar"
                icon.name: "globe"
                checked: root.currentPageId === "maps"
                shortcut: "Ctrl+2"
                onTriggered: root.navigateTo("maps")
            },
            Kirigami.Action {
                text: "Cities & Search"
                icon.name: "mark-location"
                checked: root.currentPageId === "cities"
                shortcut: "Ctrl+3"
                onTriggered: root.navigateTo("cities")
            },
            Kirigami.Action {
                separator: true
            },
            Kirigami.Action {
                text: "Settings & Providers"
                icon.name: "configure"
                checked: root.currentPageId === "settings"
                shortcut: "Ctrl+4"
                onTriggered: root.navigateTo("settings")
            },
            Kirigami.Action {
                text: "Refresh Now"
                icon.name: "view-refresh"
                shortcut: "Ctrl+R"
                onTriggered: weatherController.refreshAll()
            }
        ]
    }

    pageStack.initialPage: Kirigami.Page {
        padding: 0
        leftPadding: 0
        rightPadding: 0
        topPadding: 0
        bottomPadding: 0
        globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None

        StackLayout {
            anchors.fill: parent
            currentIndex: root.currentPageIndex

            DashboardPage {
                controller: weatherController
                onOpenMapsRequested: root.navigateTo("maps")
                onOpenMapsLayerRequested: (layerId) => {
                    root.navigateTo("maps")
                    mapsPage.selectLayerById(layerId, true)
                }
                onOpenCitiesRequested: root.navigateTo("cities")
            }

            MovingMapsPage {
                id: mapsPage
                controller: weatherController
            }

            CitiesPage {
                controller: weatherController
                onCitySelected: root.navigateTo("dashboard")
            }

            SettingsPage {
                controller: weatherController
            }
        }
    }
}
