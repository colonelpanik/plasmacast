import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

MapTimelineBar {
    id: root

    required property WeatherController controller
    readonly property var radar: controller ? controller.radarModel : null

    function computeSpeedLabel() {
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

    readonly property bool isFc: Boolean(radar && radar.currentIsForecast)
    readonly property string seriesForecastKind: {
        if (!radar) return ""
        if (radar.currentForecastKind && radar.currentForecastKind !== "") return radar.currentForecastKind
        const arr = radar.framesAsVariant
        if (arr && arr.length > 0 && arr[arr.length - 1].forecastKind) {
            return String(arr[arr.length - 1].forecastKind)
        }
        return ""
    }
    readonly property bool isBlend: seriesForecastKind === "blend"
    readonly property bool isAdvect: seriesForecastKind === "advect"
    readonly property color forecastAccent: isBlend
        ? ThemeTokens.forecastBlend
        : (isAdvect ? ThemeTokens.forecastAdvect : ThemeTokens.forecastModel)

    frameCount: radar ? radar.count : 0
    currentIndex: radar ? radar.currentIndex : 0
    playing: Boolean(radar && radar.playing)
    speedLabel: computeSpeedLabel()
    showForecastGuide: Boolean(radar && radar.hasForecastFrames && radar.count > 1)
    nowFraction: (radar && radar.count > 1)
        ? Math.max(0.0, Math.min(1.0, radar.nowIndex / (radar.count - 1)))
        : 1.0
    futureGuideColor: Qt.alpha(forecastAccent, 0.65)
    timestampFill: isFc
        ? Qt.alpha(forecastAccent, 0.24)
        : Qt.alpha(Kirigami.Theme.highlightColor, 0.18)
    timestampBorder: isFc
        ? Qt.alpha(forecastAccent, 0.55)
        : "transparent"
    timestampText: {
        if (!radar) return "--:--"
        const base = radar.currentTimestampLabel
        if (radar.currentIsForecast) {
            if (root.compact) return base
            if (radar.currentForecastKind === "blend") return base + " • Blended"
            return base + (radar.currentForecastKind === "advect" ? " • Projected" : " • Forecast")
        }
        if (radar.hasForecastFrames && radar.currentIndex === radar.nowIndex) {
            return "Now (" + base + ")"
        }
        return base
    }
    showFutureToggle: Boolean(radar && radar.activeSource !== "owm" && radar.activeSource !== "eumetsat_lightning")
    futureChecked: Boolean(radar && radar.futureRadarEnabled)

    onStepBackwardRequested: {
        if (radar) {
            radar.playing = false
            radar.stepBackward()
        }
    }
    onTogglePlayRequested: if (radar) radar.togglePlayback()
    onStepForwardRequested: {
        if (radar) {
            radar.playing = false
            radar.stepForward()
        }
    }
    onCycleSpeedRequested: cycleSpeed()
    onFrameScrubbed: (idx) => { if (radar) radar.currentIndex = idx }
    onFutureToggled: (checked) => { if (radar) radar.futureRadarEnabled = checked }
    onRefreshRequested: if (radar) radar.refresh()

    RadarSourceCombo {
        controller: root.controller
        mode: "activeCity"
        Layout.fillWidth: root.compact
        implicitWidth: root.compact ? 160 : 245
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

    QQC2.Label {
        visible: !root.compact
        Layout.fillWidth: true
        Layout.leftMargin: 6
        Layout.rightMargin: 6
        readonly property bool isDarkUi: Kirigami.Theme.backgroundColor.hslLightness < 0.5
        text: root.controller ? root.controller.basemapAttribution(isDarkUi) : ""
        font.pointSize: Kirigami.Theme.smallFont.pointSize
        opacity: 0.72
        elide: Text.ElideRight
    }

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
