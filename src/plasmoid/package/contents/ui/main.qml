import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid
import org.kde.plasma.components as PlasmaComponents
import org.colonelpanik.plasmacast.core

PlasmoidItem {
    id: root

    WeatherController {
        id: weatherController
    }

    Plasmoid.icon: weatherController.currentWeather.valid ? weatherController.currentWeather.iconName : "weather-few-clouds"
    Plasmoid.backgroundHints: (Plasmoid.formFactor === PlasmaCore.Types.Planar && Plasmoid.configuration.desktopTransparentBackground)
        ? PlasmaCore.Types.ShadowBackground
        : PlasmaCore.Types.DefaultBackground

    toolTipMainText: {
        if (!weatherController.activeLocation || weatherController.activeLocation.name === "") {
            return "PlasmaCast"
        }
        if (!weatherController.currentWeather.valid) {
            return weatherController.activeLocation.name
        }
        return weatherController.activeLocation.name + " — " + weatherController.formatTemp(weatherController.currentWeather.temperatureC)
    }

    toolTipSubText: {
        if (!weatherController.currentWeather.valid) {
            return weatherController.loading ? "Updating weather..." : "Click to search for your city"
        }
        let lines = []
        lines.push(weatherController.currentWeather.conditionText
            + " • Feels " + weatherController.formatTemp(weatherController.currentWeather.feelsLikeC)
            + " • H: " + weatherController.formatTemp(weatherController.todayHighC, false)
            + " / L: " + weatherController.formatTemp(weatherController.todayLowC, false))
        let second = "Wind " + weatherController.formatWind(weatherController.currentWeather.windSpeedKmh)
            + " " + weatherController.formatWindDirection(weatherController.currentWeather.windDirectionDeg)
            + " • Humidity " + weatherController.currentWeather.humidity + "%"
        if (weatherController.currentUsAqi >= 0) {
            second += " • AQI " + weatherController.currentUsAqi + " (" + weatherController.currentAqiCategory + ")"
        }
        lines.push(second)
        if (weatherController.nextPrecipSummary !== "") {
            lines.push(weatherController.nextPrecipSummary)
        }
        if (weatherController.alertCount > 0) {
            const firstEv = weatherController.activeAlerts[0].event || "Weather Alert"
            lines.push("⚠ " + firstEv + (weatherController.alertCount > 1 ? (" (+" + (weatherController.alertCount - 1) + " more)") : ""))
        }
        if (weatherController.savedLocations.count > 1) {
            lines.push("Scroll wheel on icon to switch cities")
        }
        return lines.join("\n")
    }

    switchWidth: Kirigami.Units.gridUnit * 14
    switchHeight: Kirigami.Units.gridUnit * 16

    compactRepresentation: CompactRepresentation {
        controller: weatherController
        onToggleExpandedRequested: root.expanded = !root.expanded
    }

    fullRepresentation: Item {
        id: fullRoot

        Layout.preferredWidth: Kirigami.Units.gridUnit * 25
        Layout.preferredHeight: Kirigami.Units.gridUnit * 33
        Layout.minimumWidth: Kirigami.Units.gridUnit * 20
        Layout.minimumHeight: Kirigami.Units.gridUnit * 24

        property int currentTab: Plasmoid.configuration.defaultTab || 0
        readonly property bool desktopGlassMode: Plasmoid.formFactor === PlasmaCore.Types.Planar
            && Boolean(Plasmoid.configuration.desktopTransparentBackground)

        DesktopGlassCard {
            visible: fullRoot.desktopGlassMode
            anchors.fill: parent
            controller: weatherController
        }

        ColumnLayout {
            visible: !fullRoot.desktopGlassMode
            anchors.fill: parent
            anchors.margins: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing

            // Header bar: city selector + refresh + launch full app
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing

                PlasmaComponents.ComboBox {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    model: weatherController.savedLocations
                    textRole: "displayName"
                    currentIndex: weatherController.settings.activeLocationIndex
                    onActivated: (idx) => weatherController.selectLocation(idx)
                }

                PlasmaComponents.ToolButton {
                    id: headerRefreshBtn
                    icon.name: "view-refresh"
                    display: PlasmaComponents.AbstractButton.IconOnly
                    text: "Refresh weather & radar"
                    enabled: !weatherController.loading
                    onClicked: {
                        weatherController.refreshWeather()
                        weatherController.radarModel.refresh()
                    }
                    PlasmaComponents.ToolTip {
                        text: headerRefreshBtn.text
                        delay: Kirigami.Units.toolTipDelay
                        visible: headerRefreshBtn.hovered && !headerRefreshBtn.pressed
                        y: headerRefreshBtn.height + Kirigami.Units.smallSpacing
                        x: headerRefreshBtn.width - implicitWidth
                    }
                }

                PlasmaComponents.ToolButton {
                    id: headerOpenAppBtn
                    icon.name: "window-new"
                    display: PlasmaComponents.AbstractButton.IconOnly
                    text: "Open PlasmaCast full app"
                    onClicked: weatherController.openFullApp(fullRoot.currentTab === 1 ? "maps" : "dashboard")
                    PlasmaComponents.ToolTip {
                        text: headerOpenAppBtn.text
                        delay: Kirigami.Units.toolTipDelay
                        visible: headerOpenAppBtn.hovered && !headerOpenAppBtn.pressed
                        y: headerOpenAppBtn.height + Kirigami.Units.smallSpacing
                        x: headerOpenAppBtn.width - implicitWidth
                    }
                }
            }

            PlasmaComponents.TabBar {
                Layout.fillWidth: true
                currentIndex: fullRoot.currentTab
                onCurrentIndexChanged: fullRoot.currentTab = currentIndex

                PlasmaComponents.TabButton { text: "Overview"; icon.name: "weather-few-clouds" }
                PlasmaComponents.TabButton { text: "Radar"; icon.name: "globe" }
                PlasmaComponents.TabButton { text: "Cities"; icon.name: "mark-location" }
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: weatherController.errorString !== ""
                type: Kirigami.MessageType.Warning
                text: weatherController.errorString
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: fullRoot.currentTab

                OverviewTab {
                    controller: weatherController
                }

                // TAB 1: Native Lightweight Radar Map (no Chromium inside plasmashell!)
                ColumnLayout {
                    spacing: Kirigami.Units.smallSpacing

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: ThemeTokens.radiusMd
                        clip: true
                        border.color: ThemeTokens.subtleBorder(0.14)

                        NativeRadarMap {
                            anchors.fill: parent
                            controller: weatherController
                            compactControls: true
                        }
                    }

                    RadarTimelineBar {
                        Layout.fillWidth: true
                        controller: weatherController
                        compact: true
                    }

                    PlasmaComponents.Button {
                        Layout.fillWidth: true
                        text: "Open Full Moving Maps (Wind, Temp & HD Radar)"
                        icon.name: "globe"
                        onClicked: weatherController.openFullApp("maps")
                    }
                }

                CitiesTab {
                    controller: weatherController
                    onCityActivated: fullRoot.currentTab = 0
                }
            }
        }
    }
}
