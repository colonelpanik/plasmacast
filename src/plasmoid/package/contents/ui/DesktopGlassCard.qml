import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PlasmaComponents
import org.colonelpanik.plasmacast.core

HeroAtmosphericBackdrop {
    id: root

    required property WeatherController controller

    wmoCode: root.controller.currentWeather.wmoCode
    isDay: root.controller.currentWeather.isDay
    validWeather: root.controller.currentWeather.valid
    tintStrength: 0.72
    ambientEnabled: false
    radius: ThemeTokens.radiusHero

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.smallSpacing

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            PlasmaComponents.Label {
                Layout.fillWidth: true
                text: root.controller.activeLocation && root.controller.activeLocation.name !== ""
                    ? root.controller.activeLocation.displayName : "PlasmaCast"
                font.bold: true
                elide: Text.ElideRight
            }
            PlasmaComponents.ToolButton {
                id: glassRefreshBtn
                icon.name: "view-refresh"
                display: PlasmaComponents.AbstractButton.IconOnly
                text: "Refresh weather & radar"
                enabled: !root.controller.loading
                onClicked: root.controller.refreshAll()
                PlasmaComponents.ToolTip {
                    text: glassRefreshBtn.text
                    delay: Kirigami.Units.toolTipDelay
                    visible: glassRefreshBtn.hovered && !glassRefreshBtn.pressed
                    y: glassRefreshBtn.height + Kirigami.Units.smallSpacing
                    x: glassRefreshBtn.width - implicitWidth
                }
            }
            PlasmaComponents.ToolButton {
                id: glassOpenAppBtn
                icon.name: "window-new"
                display: PlasmaComponents.AbstractButton.IconOnly
                text: "Open PlasmaCast full app"
                onClicked: root.controller.openFullApp("dashboard")
                PlasmaComponents.ToolTip {
                    text: glassOpenAppBtn.text
                    delay: Kirigami.Units.toolTipDelay
                    visible: glassOpenAppBtn.hovered && !glassOpenAppBtn.pressed
                    y: glassOpenAppBtn.height + Kirigami.Units.smallSpacing
                    x: glassOpenAppBtn.width - implicitWidth
                }
            }
        }

        // Compact alert banner
        Rectangle {
            id: glassAlertBanner
            visible: root.controller.alertCount > 0
            Layout.fillWidth: true
            radius: 8
            readonly property var firstAlert: root.controller.activeAlerts.length > 0 ? root.controller.activeAlerts[0] : ({})
            readonly property bool severe: Boolean(firstAlert && (firstAlert.severity === "Extreme" || firstAlert.severity === "Severe"))
            readonly property color accent: severe ? ThemeTokens.alertSevere : ThemeTokens.alertModerate
            color: Qt.alpha(accent, 0.24)
            border.color: Qt.alpha(accent, 0.65)
            implicitHeight: glassAlertRow.implicitHeight + 10

            RowLayout {
                id: glassAlertRow
                anchors.fill: parent
                anchors.margins: 5
                spacing: 6
                Kirigami.Icon {
                    source: "dialog-warning"
                    color: glassAlertBanner.accent
                    implicitWidth: 16
                    implicitHeight: 16
                }
                PlasmaComponents.Label {
                    Layout.fillWidth: true
                    text: {
                        const ev = glassAlertBanner.firstAlert.headline || glassAlertBanner.firstAlert.event || "Weather Alert"
                        return root.controller.alertCount > 1
                            ? (ev + " (+" + (root.controller.alertCount - 1) + ")")
                            : ev
                    }
                    font.bold: true
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                    elide: Text.ElideRight
                }
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.controller.openFullApp("dashboard")
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Kirigami.Icon {
                source: root.controller.currentWeather.valid ? root.controller.currentWeather.iconName : "weather-few-clouds"
                Layout.preferredWidth: 58
                Layout.preferredHeight: 58
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                PlasmaComponents.Label {
                    text: root.controller.currentWeather.valid
                        ? root.controller.formatTemp(root.controller.currentWeather.temperatureC) : "--°"
                    font.pointSize: Math.round(Kirigami.Theme.defaultFont.pointSize * 2.4)
                    font.bold: true
                }
                PlasmaComponents.Label {
                    text: root.controller.currentWeather.valid
                        ? (root.controller.currentWeather.conditionText
                           + " • H: " + root.controller.formatTemp(root.controller.todayHighC, false)
                           + " L: " + root.controller.formatTemp(root.controller.todayLowC, false))
                        : "Loading..."
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                    opacity: 0.85
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                RowLayout {
                    visible: root.controller.nextPrecipSummary !== ""
                    Layout.fillWidth: true
                    spacing: 4
                    Kirigami.Icon {
                        source: "qrc:/plasmacast/icons/glyph-drop.svg"
                        isMask: true
                        color: ThemeTokens.precipRain
                        implicitWidth: 11
                        implicitHeight: 11
                    }
                    PlasmaComponents.Label {
                        text: root.controller.nextPrecipSummary
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        color: ThemeTokens.precipRain
                        font.bold: true
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: root.controller.dailyModel
                delegate: ColumnLayout {
                    required property int index
                    required property string dayLabel
                    required property string iconName
                    required property int tempMinDisplay
                    required property int tempMaxDisplay
                    visible: index < 5
                    Layout.fillWidth: true
                    spacing: 2
                    PlasmaComponents.Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: index === 0 ? "Today" : dayLabel.slice(0, 3)
                        font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                        opacity: 0.78
                    }
                    Kirigami.Icon {
                        Layout.alignment: Qt.AlignHCenter
                        source: iconName
                        implicitWidth: 20
                        implicitHeight: 20
                    }
                    PlasmaComponents.Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: tempMaxDisplay + "° / " + tempMinDisplay + "°"
                        font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                        font.bold: true
                    }
                }
            }
        }
    }
}
