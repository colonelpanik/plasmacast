import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

Rectangle {
    id: root

    required property WeatherController controller
    property bool compact: false

    radius: 10
    color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.9)
    border.color: Qt.alpha(Kirigami.Theme.textColor, 0.16)
    implicitHeight: barLayout.implicitHeight + (compact ? 10 : 14)

    readonly property var radar: controller ? controller.radarModel : null

    function speedLabel() {
        if (!radar) return "1×"
        if (radar.playbackIntervalMs >= 900) return "0.5×"
        if (radar.playbackIntervalMs <= 350) return "2×"
        return "1×"
    }

    function cycleSpeed() {
        if (!radar) return
        if (radar.playbackIntervalMs >= 900) {
            radar.playbackIntervalMs = 550
        } else if (radar.playbackIntervalMs <= 350) {
            radar.playbackIntervalMs = 1100
        } else {
            radar.playbackIntervalMs = 275
        }
    }

    ColumnLayout {
        id: barLayout
        anchors.fill: parent
        anchors.margins: root.compact ? 6 : 10
        spacing: root.compact ? 4 : 6

        RowLayout {
            Layout.fillWidth: true
            spacing: 4

            QQC2.ToolButton {
                icon.name: "media-skip-backward"
                enabled: root.radar && root.radar.count > 1
                onClicked: {
                    if (root.radar) {
                        root.radar.playing = false
                        root.radar.stepBackward()
                    }
                }
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.text: "Previous frame"
            }

            QQC2.ToolButton {
                icon.name: root.radar && root.radar.playing ? "media-playback-pause" : "media-playback-start"
                enabled: root.radar && root.radar.count > 1
                onClicked: if (root.radar) root.radar.togglePlayback()
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.text: root.radar && root.radar.playing ? "Pause radar loop" : "Play radar loop"
            }

            QQC2.ToolButton {
                icon.name: "media-skip-forward"
                enabled: root.radar && root.radar.count > 1
                onClicked: {
                    if (root.radar) {
                        root.radar.playing = false
                        root.radar.stepForward()
                    }
                }
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.text: "Next frame"
            }

            QQC2.ToolButton {
                visible: !root.compact
                text: root.speedLabel()
                enabled: root.radar && root.radar.count > 1
                font.bold: true
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                onClicked: root.cycleSpeed()
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.text: "Cycle playback speed (0.5× / 1× / 2×)"
            }

            QQC2.Slider {
                id: frameSlider
                Layout.fillWidth: true
                from: 0
                to: root.radar && root.radar.count > 1 ? root.radar.count - 1 : 1
                stepSize: 1
                snapMode: QQC2.Slider.SnapAlways
                enabled: root.radar && root.radar.count > 1
                value: root.radar ? root.radar.currentIndex : 0
                onMoved: if (root.radar) root.radar.currentIndex = Math.round(value)
            }

            Rectangle {
                radius: 5
                color: Qt.alpha(Kirigami.Theme.highlightColor, 0.18)
                implicitWidth: tsLabel.implicitWidth + 14
                implicitHeight: tsLabel.implicitHeight + 6

                QQC2.Label {
                    id: tsLabel
                    anchors.centerIn: parent
                    text: root.radar ? root.radar.currentTimestampLabel : "--:--"
                    font.bold: true
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                }
            }

            QQC2.ToolButton {
                icon.name: "view-refresh"
                onClicked: if (root.radar) root.radar.refresh()
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.text: "Refresh radar frames"
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            QQC2.ComboBox {
                id: sourceCombo
                Layout.fillWidth: root.compact
                implicitWidth: root.compact ? 160 : 245
                textRole: "label"
                valueRole: "id"
                model: [
                    { id: "auto", label: root.controller ? root.controller.autoDetectedRadarLabel : "Auto (Best for City)" },
                    { id: "eumetsat_rain", label: "EUMETSAT Europe/Africa Rain (Free)" },
                    { id: "dwd_eu", label: "DWD Europe Radar (Free)" },
                    { id: "nexrad", label: "IEM NEXRAD (US HD, Free)" },
                    { id: "geomet_ca", label: "MSC GeoMet (Canada 1km, Free)" },
                    { id: "rainviewer", label: "RainViewer (Global, Free)" },
                    { id: "owm", label: "OpenWeatherMap (API Key)" }
                ]
                currentIndex: {
                    const src = root.controller ? root.controller.activeCityRadarChoice : "auto"
                    const ids = ["auto", "eumetsat_rain", "dwd_eu", "nexrad", "geomet_ca", "rainviewer", "owm"]
                    const idx = ids.indexOf(src)
                    return idx >= 0 ? idx : 0
                }
                onActivated: {
                    if (root.controller) {
                        root.controller.setRadarSourceForActiveCity(currentValue)
                    }
                }
            }

            QQC2.ComboBox {
                visible: root.controller && root.controller.resolvedRadarSource === "owm"
                implicitWidth: 135
                textRole: "label"
                valueRole: "id"
                model: [
                    { id: "precipitation_new", label: "Precipitation" },
                    { id: "clouds_new", label: "Clouds" },
                    { id: "temp_new", label: "Temperature" },
                    { id: "wind_new", label: "Wind Speed" },
                    { id: "pressure_new", label: "Pressure" }
                ]
                currentIndex: {
                    const lyr = root.controller && root.controller.settings ? root.controller.settings.owmMapLayer : "precipitation_new"
                    const ids = ["precipitation_new", "clouds_new", "temp_new", "wind_new", "pressure_new"]
                    const idx = ids.indexOf(lyr)
                    return idx >= 0 ? idx : 0
                }
                onActivated: {
                    if (root.controller && root.controller.settings) {
                        root.controller.settings.owmMapLayer = currentValue
                    }
                }
            }

            Item { Layout.fillWidth: !root.compact }

            QQC2.Label {
                visible: !root.compact
                text: "Opacity"
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                opacity: 0.75
            }

            QQC2.Slider {
                visible: !root.compact
                implicitWidth: 85
                from: 0.2
                to: 1.0
                value: root.radar ? root.radar.opacity : 0.72
                onMoved: {
                    if (root.radar) root.radar.opacity = value
                    if (root.controller && root.controller.settings) {
                        root.controller.settings.lastMapOpacity = value
                    }
                }
            }
        }
    }
}
