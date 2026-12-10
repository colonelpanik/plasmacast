import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

Kirigami.Page {
    id: root

    required property WeatherController controller

    title: "Moving Maps & Radar"
    padding: 0
    leftPadding: 0
    rightPadding: 0
    topPadding: 0
    bottomPadding: 0

    property bool useWebMovingMap: true
    property string activeLayer: "radar"
    property string activeLayerKind: "radar" // "radar" | "overlay" | "weatherGrid" | "aqGrid"
    property int forecastFrameIndex: 0
    property bool forecastPlaying: false
    property double forecastOpacity: controller && controller.settings ? controller.settings.lastMapOpacity : 0.76
    property double playbackSpeedMultiplier: 1.0 // 0.5 | 1.0 | 2.0
    property var forecastTimestamps: []
    property bool restoredSavedLayer: false

    property var overlayFramesList: []
    property int overlayFrameIndex: 0
    property bool overlayPlaying: false

    readonly property bool isRadarLayer: activeLayerKind === "radar"
    readonly property bool isOverlayLayer: activeLayerKind === "overlay"
    readonly property bool isGridLayer: activeLayerKind === "weatherGrid" || activeLayerKind === "aqGrid"
    readonly property var layersModel: controller ? controller.availableMapLayers : []

    function playbackSpeedLabel() {
        if (playbackSpeedMultiplier <= 0.6) return "0.5×"
        if (playbackSpeedMultiplier >= 1.8) return "2×"
        return "1×"
    }

    function cyclePlaybackSpeed() {
        if (playbackSpeedMultiplier <= 0.6) {
            playbackSpeedMultiplier = 1.0
        } else if (playbackSpeedMultiplier >= 1.8) {
            playbackSpeedMultiplier = 0.5
        } else {
            playbackSpeedMultiplier = 2.0
        }
    }

    function togglePlayActiveLayer() {
        if (isRadarLayer && controller && controller.radarModel) {
            controller.radarModel.togglePlay()
        } else if (isOverlayLayer && overlayFramesList.length > 1) {
            overlayPlaying = !overlayPlaying
        } else if (isGridLayer) {
            forecastPlaying = !forecastPlaying
        }
    }

    function stepActiveLayerFrame(delta) {
        if (isRadarLayer && controller && controller.radarModel) {
            controller.radarModel.playing = false
            const total = Math.max(1, controller.radarModel.frameCount)
            controller.radarModel.currentIndex = (controller.radarModel.currentIndex + delta + total) % total
        } else if (isOverlayLayer && overlayFramesList.length > 1) {
            overlayPlaying = false
            const total = overlayFramesList.length
            overlayFrameIndex = (overlayFrameIndex + delta + total) % total
        } else if (isGridLayer) {
            forecastPlaying = false
            const total = Math.max(1, forecastTimestamps.length || 24)
            forecastFrameIndex = (forecastFrameIndex + delta + total) % total
        }
    }

    function stepMapLayer(delta) {
        const list = layersModel
        if (!list || list.length <= 1) return
        let cur = 0
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === activeLayer) {
                cur = i
                break
            }
        }
        const next = (cur + delta + list.length) % list.length
        selectLayer(list[next].id, list[next].kind, true)
    }

    Shortcut { enabled: root.visible; sequence: "Space"; onActivated: root.togglePlayActiveLayer() }
    Shortcut { enabled: root.visible; sequence: "Left"; onActivated: root.stepActiveLayerFrame(-1) }
    Shortcut { enabled: root.visible; sequence: "Right"; onActivated: root.stepActiveLayerFrame(1) }
    Shortcut { enabled: root.visible; sequence: "["; onActivated: root.stepMapLayer(-1) }
    Shortcut { enabled: root.visible; sequence: "]"; onActivated: root.stepMapLayer(1) }
    Shortcut { enabled: root.visible && root.useWebMovingMap; sequence: "+"; onActivated: webMap.zoomIn() }
    Shortcut { enabled: root.visible && root.useWebMovingMap; sequence: "="; onActivated: webMap.zoomIn() }
    Shortcut { enabled: root.visible && root.useWebMovingMap; sequence: "-"; onActivated: webMap.zoomOut() }
    Shortcut { enabled: root.visible && root.useWebMovingMap; sequence: "0"; onActivated: webMap.recenter() }
    Shortcut {
        enabled: root.visible && root.useWebMovingMap
        sequence: "Escape"
        onActivated: {
            if (root.controller) root.controller.clearInspectPoint()
            webMap.clearInspectPin()
        }
    }

    function scrollActiveLayerIntoView() {
        const list = layersModel
        if (!list) return
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === activeLayer) {
                layerStrip.positionViewAtIndex(i, ListView.Contain)
                return
            }
        }
    }

    function selectLayerById(layerId, persistChoice) {
        const list = layersModel
        if (!list) return
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === layerId) {
                selectLayer(list[i].id, list[i].kind, persistChoice !== false)
                return
            }
        }
    }

    function isForecastOverlay(layerId) {
        return layerId === "snow" || layerId === "precip" || layerId === "pressure"
            || layerId === "humidity" || layerId === "temp" || layerId === "clouds"
            || layerId === "gusts" || layerId === "uv"
    }

    function selectLayer(layerId, layerKind, persistChoice) {
        restoredSavedLayer = true
        activeLayer = layerId
        activeLayerKind = layerKind
        if (persistChoice !== false && controller && controller.settings) {
            controller.settings.lastMapLayer = layerId
        }
        if (layerKind !== "radar" && controller && controller.radarModel) {
            controller.radarModel.playing = false
        }
        if (layerKind !== "overlay") {
            overlayPlaying = false
        }
        if (layerKind !== "weatherGrid" && layerKind !== "aqGrid") {
            forecastPlaying = false
        }
        if (layerKind === "overlay" && controller) {
            overlayFramesList = controller.overlayFramesForLayer(layerId)
            overlayFrameIndex = isForecastOverlay(layerId) ? 0 : Math.max(0, overlayFramesList.length - 1)
        }
        scrollActiveLayerIntoView()
    }

    Component.onCompleted: {
        if (controller && controller.settings) {
            forecastOpacity = controller.settings.lastMapOpacity
            if (controller.radarModel) {
                controller.radarModel.opacity = controller.settings.lastMapOpacity
            }
            if (!restoredSavedLayer && controller.settings.lastMapLayer && controller.settings.lastMapLayer !== "radar") {
                selectLayerById(controller.settings.lastMapLayer, false)
            }
        }
    }

    function ensureActiveLayerAvailable() {
        const list = layersModel
        if (!list || list.length === 0) {
            return
        }
        let found = false
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === activeLayer) {
                found = true
                if (activeLayerKind === "overlay" && controller) {
                    overlayFramesList = controller.overlayFramesForLayer(activeLayer)
                    overlayFrameIndex = isForecastOverlay(activeLayer) ? 0 : Math.max(0, overlayFramesList.length - 1)
                }
                break
            }
        }
        if (!found) {
            selectLayer("radar", "radar")
        }
    }

    Timer {
        id: forecastTimer
        interval: Math.round(650 / root.playbackSpeedMultiplier)
        repeat: true
        running: root.forecastPlaying && root.isGridLayer && root.useWebMovingMap
        onTriggered: {
            const total = Math.max(1, root.forecastTimestamps.length || 24)
            root.forecastFrameIndex = (root.forecastFrameIndex + 1) % total
        }
    }

    Timer {
        id: overlayTimer
        interval: Math.round(650 / root.playbackSpeedMultiplier)
        repeat: true
        running: root.overlayPlaying && root.isOverlayLayer && root.useWebMovingMap && root.overlayFramesList.length > 1
        onTriggered: {
            root.overlayFrameIndex = (root.overlayFrameIndex + 1) % root.overlayFramesList.length
        }
    }

    Connections {
        target: root.controller
        function onGridDataReady(gridData) {
            if (gridData && gridData.timestamps) {
                root.forecastTimestamps = gridData.timestamps
            }
        }
        function onAirQualityGridReady(gridData) {
            if (gridData && gridData.timestamps) {
                root.forecastTimestamps = gridData.timestamps
            }
        }
        function onRadarSelectionChanged() {
            root.ensureActiveLayerAvailable()
        }
        function onPeriodicRefreshTriggered() {
            if (root.isOverlayLayer && root.controller) {
                root.overlayFramesList = root.controller.overlayFramesForLayer(root.activeLayer)
                root.overlayFrameIndex = root.isForecastOverlay(root.activeLayer)
                    ? 0 : Math.max(0, root.overlayFramesList.length - 1)
            } else if (root.isGridLayer) {
                webMap.refreshGrid()
            }
        }
    }

    function formattedForecastTime() {
        if (forecastTimestamps && forecastFrameIndex < forecastTimestamps.length) {
            const raw = String(forecastTimestamps[forecastFrameIndex])
            const parts = raw.split("T")
            const hhmm = parts.length > 1 ? parts[1].slice(0, 5) : raw
            return "+" + forecastFrameIndex + "h (" + hhmm + " UTC)"
        }
        return "+" + forecastFrameIndex + "h"
    }

    actions: [
        Kirigami.Action {
            text: root.useWebMovingMap ? "Switch to Native Map" : "Switch to Moving Map"
            icon.name: root.useWebMovingMap ? "speedometer" : "globe"
            onTriggered: {
                root.useWebMovingMap = !root.useWebMovingMap
                if (!root.useWebMovingMap) {
                    root.selectLayer("radar", "radar")
                }
            }
        },
        Kirigami.Action {
            text: "Refresh"
            icon.name: "view-refresh"
            onTriggered: {
                controller.radarModel.refresh()
                if (root.isOverlayLayer) {
                    root.overlayFramesList = controller.overlayFramesForLayer(root.activeLayer)
                    root.overlayFrameIndex = root.isForecastOverlay(root.activeLayer)
                        ? 0 : Math.max(0, root.overlayFramesList.length - 1)
                }
            }
        }
    ]

    // Map viewport
    Item {
        anchors.fill: parent

        WebMovingMap {
            id: webMap
            anchors.fill: parent
            visible: root.useWebMovingMap && root.visible
            controller: root.controller
            layerMode: root.activeLayer
            layerKind: root.activeLayerKind
            forecastFrameIndex: root.forecastFrameIndex
            overlayOpacity: root.forecastOpacity
            overlayTileUrlTemplate: root.overlayFramesList && root.overlayFrameIndex >= 0 && root.overlayFrameIndex < root.overlayFramesList.length
                ? root.overlayFramesList[root.overlayFrameIndex].tileUrlTemplate : ""
            overlayExtraTileUrlTemplates: root.overlayFramesList && root.overlayFrameIndex >= 0 && root.overlayFrameIndex < root.overlayFramesList.length && root.overlayFramesList[root.overlayFrameIndex].extraTileUrlTemplates
                ? root.overlayFramesList[root.overlayFrameIndex].extraTileUrlTemplates : []
            overlayMaxNativeZoom: root.overlayFramesList && root.overlayFrameIndex >= 0 && root.overlayFrameIndex < root.overlayFramesList.length
                ? root.overlayFramesList[root.overlayFrameIndex].maxNativeZoom : 11
            overlayAttribution: {
                const _owm = root.controller && root.controller.settings ? root.controller.settings.useOwmMapOverlays : false
                const _frames = root.overlayFramesList
                return root.controller ? root.controller.overlayAttributionForLayer(root.activeLayer) : ""
            }
            animationFrames: root.isRadarLayer
                ? (root.controller && root.controller.radarModel ? root.controller.radarModel.framesAsVariant : [])
                : (root.isOverlayLayer ? root.overlayFramesList : [])
            animationPlaying: root.isRadarLayer
                ? (root.controller && root.controller.radarModel ? root.controller.radarModel.playing : false)
                : (root.isOverlayLayer ? root.overlayPlaying : false)
        }

        NativeRadarMap {
            id: nativeMap
            anchors.fill: parent
            visible: !root.useWebMovingMap && root.visible
            controller: root.controller
            topInset: layerBar.height + Kirigami.Units.largeSpacing
        }

        // Top Floating Region-Aware Scrollable Layer Strip with < / > scroll cues
        Rectangle {
            id: layerBar
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.topMargin: Kirigami.Units.largeSpacing
            anchors.leftMargin: Kirigami.Units.largeSpacing
            anchors.rightMargin: Kirigami.Units.largeSpacing
            z: 20
            radius: 12
            color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.92)
            border.color: Qt.alpha(Kirigami.Theme.textColor, 0.16)
            height: 44

            RowLayout {
                anchors.fill: parent
                anchors.margins: 4
                spacing: 2

                QQC2.ToolButton {
                    id: scrollLeftBtn
                    visible: layerStrip.contentX > 2
                    Layout.fillHeight: true
                    Layout.preferredWidth: 28
                    icon.name: "go-previous"
                    display: QQC2.AbstractButton.IconOnly
                    text: "Scroll layers left"
                    onClicked: layerStrip.scrollBy(-220)
                    QQC2.ToolTip {
                        text: scrollLeftBtn.text
                        delay: Kirigami.Units.toolTipDelay
                        visible: scrollLeftBtn.hovered && !scrollLeftBtn.pressed
                        y: scrollLeftBtn.height + Kirigami.Units.smallSpacing
                    }
                }

                ListView {
                    id: layerStrip
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    orientation: ListView.Horizontal
                    spacing: 4
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: root.layersModel

                    function scrollBy(dx) {
                        const maxScroll = Math.max(0, contentWidth - width)
                        scrollAnim.to = Math.max(0, Math.min(maxScroll, contentX + dx))
                        scrollAnim.restart()
                    }

                    NumberAnimation {
                        id: scrollAnim
                        target: layerStrip
                        property: "contentX"
                        duration: 180
                        easing.type: Easing.OutCubic
                    }

                    delegate: QQC2.ToolButton {
                        required property var modelData
                        height: layerStrip.height
                        text: modelData.label
                        icon.name: modelData.icon
                        checkable: true
                        checked: root.activeLayer === modelData.id
                        enabled: root.useWebMovingMap || !modelData.requiresWeb
                        onClicked: root.selectLayer(modelData.id, modelData.kind, true)
                    }

                    // Allow vertical scroll wheel to scroll the layer chips horizontally
                    WheelHandler {
                        onWheel: (event) => {
                            const delta = event.angleDelta.y !== 0 ? event.angleDelta.y : event.angleDelta.x
                            layerStrip.contentX = Math.max(
                                0,
                                Math.min(Math.max(0, layerStrip.contentWidth - layerStrip.width),
                                         layerStrip.contentX - delta * 0.6))
                        }
                    }
                }

                QQC2.ToolButton {
                    id: scrollRightBtn
                    visible: layerStrip.contentWidth > layerStrip.width + 2
                             && layerStrip.contentX < layerStrip.contentWidth - layerStrip.width - 2
                    Layout.fillHeight: true
                    Layout.preferredWidth: 28
                    icon.name: "go-next"
                    display: QQC2.AbstractButton.IconOnly
                    text: "More map layers"
                    onClicked: layerStrip.scrollBy(220)
                    QQC2.ToolTip {
                        text: scrollRightBtn.text
                        delay: Kirigami.Units.toolTipDelay
                        visible: scrollRightBtn.hovered && !scrollRightBtn.pressed
                        y: scrollRightBtn.height + Kirigami.Units.smallSpacing
                        x: scrollRightBtn.width - implicitWidth
                    }
                }
            }
        }

        // Floating Zoom Controls for WebMovingMap (anchored below top layer bar)
        ColumnLayout {
            visible: root.useWebMovingMap
            anchors.top: layerBar.bottom
            anchors.right: parent.right
            anchors.topMargin: Kirigami.Units.smallSpacing
            anchors.rightMargin: Kirigami.Units.largeSpacing
            spacing: 4
            z: 20

            QQC2.ToolButton {
                Layout.preferredWidth: 34
                Layout.preferredHeight: 34
                padding: 0
                onClicked: webMap.zoomIn()
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.text: "Zoom in"
                contentItem: QQC2.Label {
                    text: "+"
                    font.bold: true
                    font.pixelSize: 18
                    color: Kirigami.Theme.textColor
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 7
                    color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.92)
                    border.color: Qt.alpha(Kirigami.Theme.textColor, 0.22)
                }
            }
            QQC2.ToolButton {
                Layout.preferredWidth: 34
                Layout.preferredHeight: 34
                padding: 0
                onClicked: webMap.zoomOut()
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.text: "Zoom out"
                contentItem: QQC2.Label {
                    text: "−"
                    font.bold: true
                    font.pixelSize: 18
                    color: Kirigami.Theme.textColor
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: 7
                    color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.92)
                    border.color: Qt.alpha(Kirigami.Theme.textColor, 0.22)
                }
            }
            QQC2.ToolButton {
                Layout.preferredWidth: 34
                Layout.preferredHeight: 34
                padding: 0
                onClicked: webMap.recenter()
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.text: "Center on active city"
                contentItem: Item {
                    Kirigami.Icon {
                        anchors.centerIn: parent
                        source: "mark-location"
                        implicitWidth: 18
                        implicitHeight: 18
                    }
                }
                background: Rectangle {
                    radius: 7
                    color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.92)
                    border.color: Qt.alpha(Kirigami.Theme.textColor, 0.22)
                }
            }
        }

        // Click-anywhere Pin & Inspect Weather Readout Card
        Rectangle {
            id: inspectCard
            readonly property var pt: root.controller ? root.controller.inspectedPoint : ({})
            visible: root.useWebMovingMap && Boolean(pt) && (pt.loading === true || pt.valid === true || Boolean(pt.error && pt.error.length > 0))
            anchors.top: legendCard.bottom
            anchors.left: parent.left
            anchors.topMargin: Kirigami.Units.smallSpacing
            anchors.leftMargin: Kirigami.Units.largeSpacing
            z: 22
            radius: 10
            color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.94)
            border.color: Qt.alpha("#f97316", 0.55)
            border.width: 1.5
            width: 272
            implicitHeight: inspectCol.implicitHeight + 18

            ColumnLayout {
                id: inspectCol
                anchors.fill: parent
                anchors.margins: 10
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Kirigami.Icon {
                        source: "mark-location"
                        color: "#f97316"
                        implicitWidth: 16
                        implicitHeight: 16
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        QQC2.Label {
                            text: inspectCard.pt.placeName || inspectCard.pt.coordLabel || ""
                            font.bold: true
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        QQC2.Label {
                            text: inspectCard.pt.coordLabel || ""
                            visible: Boolean(inspectCard.pt.placeName && inspectCard.pt.placeName !== inspectCard.pt.coordLabel)
                            font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                            opacity: 0.7
                        }
                    }

                    QQC2.ToolButton {
                        icon.name: "window-close"
                        display: QQC2.AbstractButton.IconOnly
                        implicitWidth: 24
                        implicitHeight: 24
                        padding: 0
                        onClicked: {
                            if (root.controller) {
                                root.controller.clearInspectPoint()
                            }
                            webMap.clearInspectPin()
                        }
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.text: "Dismiss pin"
                    }
                }

                RowLayout {
                    visible: inspectCard.pt.loading === true
                    Layout.fillWidth: true
                    spacing: 8
                    QQC2.BusyIndicator {
                        running: inspectCard.pt.loading === true
                        implicitWidth: 18
                        implicitHeight: 18
                    }
                    QQC2.Label {
                        text: "Reading live weather..."
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.8
                    }
                }

                QQC2.Label {
                    visible: !inspectCard.pt.loading && Boolean(inspectCard.pt.error && inspectCard.pt.error.length > 0)
                    text: inspectCard.pt.error || ""
                    color: Kirigami.Theme.negativeTextColor
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                RowLayout {
                    visible: inspectCard.pt.valid === true
                    Layout.fillWidth: true
                    spacing: 10

                    Kirigami.Icon {
                        source: inspectCard.pt.iconName || "weather-clear"
                        implicitWidth: 34
                        implicitHeight: 34
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        QQC2.Label {
                            text: inspectCard.pt.tempText || ""
                            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.45
                            font.bold: true
                        }
                        QQC2.Label {
                            text: inspectCard.pt.conditionText || ""
                            font.pointSize: Kirigami.Theme.smallFont.pointSize
                            opacity: 0.85
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                }

                GridLayout {
                    visible: inspectCard.pt.valid === true
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 10
                    rowSpacing: 3

                    QQC2.Label {
                        text: "Wind: " + (inspectCard.pt.windText || "—")
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.85
                    }
                    QQC2.Label {
                        text: "Humidity: " + (inspectCard.pt.humidityText || "—")
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.85
                    }
                    QQC2.Label {
                        text: "Pressure: " + (inspectCard.pt.pressureText || "—")
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.85
                    }
                    QQC2.Label {
                        text: "Precip: " + (inspectCard.pt.precipText || "—")
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.85
                    }
                }

                QQC2.Button {
                    visible: inspectCard.pt.valid === true
                    Layout.fillWidth: true
                    text: "Save as City"
                    icon.name: "list-add"
                    onClicked: {
                        if (root.controller) {
                            root.controller.saveInspectedPointAsCity()
                        }
                        webMap.clearInspectPin()
                    }
                }
            }
        }

        // Dynamic Meteorological Color Legend (anchored cleanly below top layer bar)
        Rectangle {
            id: legendCard
            visible: root.useWebMovingMap
            anchors.top: layerBar.bottom
            anchors.left: parent.left
            anchors.topMargin: Kirigami.Units.smallSpacing
            anchors.leftMargin: Kirigami.Units.largeSpacing
            z: 20
            radius: 10
            color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.92)
            border.color: Qt.alpha(Kirigami.Theme.textColor, 0.16)
            implicitWidth: Math.max(230, legendCol.implicitWidth + 20)
            implicitHeight: legendCol.implicitHeight + 16

            readonly property bool imperial: root.controller && root.controller.settings
                ? root.controller.settings.isImperial : false
            readonly property string radarSource: root.controller && root.controller.radarModel
                ? root.controller.radarModel.activeSource : "rainviewer"
            readonly property bool inEumetsatDisk: root.controller && root.controller.activeLocation
                ? (root.controller.activeLocation.latitude >= -55.0 && root.controller.activeLocation.latitude <= 72.0
                   && root.controller.activeLocation.longitude >= -55.0 && root.controller.activeLocation.longitude <= 55.0)
                : false

            ColumnLayout {
                id: legendCol
                anchors.fill: parent
                anchors.margins: 10
                spacing: 5

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    QQC2.Label {
                        text: {
                            switch (root.activeLayer) {
                            case "satellite": return "IR Satellite Cloud Tops"
                            case "lightning": return "Live Lightning"
                            case "storms": return "Storm Cells (RDT)"
                            case "us_alerts": return "NOAA NWS Alerts"
                            case "fires": return "Active Wildfires (FRP)"
                            case "wind": return "Wind Speed"
                            case "gusts": return "Wind Gusts"
                            case "temp": return "Temperature"
                            case "pressure": return "Pressure & Isobars"
                            case "clouds": return "Cloud Cover"
                            case "precip": return "Rain Forecast"
                            case "snow": return "Snowfall"
                            case "humidity": return "Relative Humidity"
                            case "uv": return "UV Index"
                            case "aqi": return "Air Quality (Live Stations)"
                            case "dust": return "Dust Plumes"
                            case "pollen": return "Pollen (Europe)"
                            default:
                                switch (legendCard.radarSource) {
                                case "eumetsat_rain": return "EUMETSAT Rain Rate"
                                case "dwd_eu": return "DWD Rain Radar"
                                case "geomet_ca": return "MSC GeoMet Radar"
                                case "nexrad": return "NEXRAD Reflectivity"
                                default: return "Precipitation Radar"
                                }
                            }
                        }
                        font.bold: true
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                    }
                    Item { Layout.fillWidth: true }
                    QQC2.Label {
                        text: {
                            switch (root.activeLayer) {
                            case "satellite": return "Cold Tops"
                            case "lightning": return "flashes / 5m"
                            case "storms": return "EU/Africa"
                            case "us_alerts": return "Live WWA"
                            case "fires": return "MW"
                            case "wind":
                            case "gusts": return legendCard.imperial ? "mph" : "km/h"
                            case "temp": return legendCard.imperial ? "°F" : "°C"
                            case "pressure": return "hPa (4hPa)"
                            case "clouds":
                            case "humidity": return "%"
                            case "precip": return legendCard.imperial ? "in/h" : "mm/h"
                            case "snow": return legendCard.imperial ? "in/h" : "cm/h"
                            case "uv": return "Index"
                            case "aqi": return "US EPA AQI"
                            case "dust": return legendCard.inEumetsatDisk ? "MTG Dust RGB" : "MODIS AOD"
                            case "pollen": return "grains/m³"
                            default:
                                switch (legendCard.radarSource) {
                                case "eumetsat_rain":
                                case "dwd_eu":
                                case "geomet_ca":
                                    return legendCard.imperial ? "in/h" : "mm/h"
                                case "nexrad":
                                    return "dBZ"
                                default:
                                    return "Intensity"
                                }
                            }
                        }
                        font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                        opacity: 0.7
                    }
                }

                // EUMETSAT MTG H40B official rainfall intensity gradient (0..50+ mm/h linear)
                Rectangle {
                    visible: root.activeLayer === "radar" && legendCard.radarSource === "eumetsat_rain"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#ccffcc" }
                        GradientStop { position: 0.08; color: "#99e599" }
                        GradientStop { position: 0.14; color: "#66cc66" }
                        GradientStop { position: 0.19; color: "#33b233" }
                        GradientStop { position: 0.21; color: "#3399cc" }
                        GradientStop { position: 0.30; color: "#3366ff" }
                        GradientStop { position: 0.40; color: "#0000ff" }
                        GradientStop { position: 0.50; color: "#6600cc" }
                        GradientStop { position: 0.60; color: "#9933cc" }
                        GradientStop { position: 0.80; color: "#cc0099" }
                        GradientStop { position: 0.96; color: "#cc0099" }
                        GradientStop { position: 1.00; color: "#7f007f" }
                    }
                }

                // DWD Niederschlagsradar official gradient (0.1..150+ mm/h)
                Rectangle {
                    visible: root.activeLayer === "radar" && legendCard.radarSource === "dwd_eu"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#33ffff" }
                        GradientStop { position: 0.14; color: "#019934" }
                        GradientStop { position: 0.29; color: "#99cc01" }
                        GradientStop { position: 0.43; color: "#ffff01" }
                        GradientStop { position: 0.57; color: "#ff8901" }
                        GradientStop { position: 0.71; color: "#fe0000" }
                        GradientStop { position: 0.86; color: "#cc0098" }
                        GradientStop { position: 0.93; color: "#6600cb" }
                        GradientStop { position: 1.00; color: "#0000fe" }
                    }
                }

                // MSC GeoMet Canada RADAR_1KM_RRAI official gradient (0.1..200+ mm/h)
                Rectangle {
                    visible: root.activeLayer === "radar" && legendCard.radarSource === "geomet_ca"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#92c9fe" }
                        GradientStop { position: 0.12; color: "#00a9e5" }
                        GradientStop { position: 0.20; color: "#00e737" }
                        GradientStop { position: 0.32; color: "#009800" }
                        GradientStop { position: 0.44; color: "#f3f800" }
                        GradientStop { position: 0.56; color: "#feb200" }
                        GradientStop { position: 0.66; color: "#fe4000" }
                        GradientStop { position: 0.78; color: "#f6069d" }
                        GradientStop { position: 0.88; color: "#6c069f" }
                        GradientStop { position: 1.00; color: "#300049" }
                    }
                }

                // IEM / NOAA NEXRAD N0Q reflectivity gradient (5..65+ dBZ)
                Rectangle {
                    visible: root.activeLayer === "radar" && legendCard.radarSource === "nexrad"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#64a0c8" }
                        GradientStop { position: 0.14; color: "#04e9e7" }
                        GradientStop { position: 0.32; color: "#00ff00" }
                        GradientStop { position: 0.50; color: "#009000" }
                        GradientStop { position: 0.66; color: "#ffff00" }
                        GradientStop { position: 0.76; color: "#ff9000" }
                        GradientStop { position: 0.88; color: "#ff0000" }
                        GradientStop { position: 1.00; color: "#ff00ff" }
                    }
                }

                // RainViewer Universal Blue (scheme 2) / OWM fallback radar gradient
                Rectangle {
                    visible: root.activeLayer === "radar"
                             && legendCard.radarSource !== "eumetsat_rain"
                             && legendCard.radarSource !== "dwd_eu"
                             && legendCard.radarSource !== "geomet_ca"
                             && legendCard.radarSource !== "nexrad"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#88ddee" }
                        GradientStop { position: 0.25; color: "#0099ff" }
                        GradientStop { position: 0.48; color: "#0055cc" }
                        GradientStop { position: 0.65; color: "#ffee00" }
                        GradientStop { position: 0.80; color: "#ff8800" }
                        GradientStop { position: 0.92; color: "#dd0000" }
                        GradientStop { position: 1.00; color: "#cc00aa" }
                    }
                }

                // MSC GeoMet GDPS 15km Precipitation Rate official gradient (0.01..50+ mm/h)
                Rectangle {
                    visible: root.activeLayer === "precip"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#00007f" }
                        GradientStop { position: 0.14; color: "#0000e7" }
                        GradientStop { position: 0.28; color: "#007efd" }
                        GradientStop { position: 0.42; color: "#19fce4" }
                        GradientStop { position: 0.56; color: "#98fd65" }
                        GradientStop { position: 0.70; color: "#fde400" }
                        GradientStop { position: 0.82; color: "#fd6500" }
                        GradientStop { position: 0.92; color: "#e70000" }
                        GradientStop { position: 1.00; color: "#7f0000" }
                    }
                }

                // IR Satellite gradient
                Rectangle {
                    visible: root.activeLayer === "satellite"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    border.color: Qt.alpha(Kirigami.Theme.textColor, 0.2)
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "#1e293b" }
                        GradientStop { position: 0.5; color: "#94a3b8" }
                        GradientStop { position: 1.0; color: "#ffffff" }
                    }
                }

                // EUMETSAT MTG Lightning Imager & Wildfires (FRP) official YlOrRd gradient
                Rectangle {
                    visible: root.activeLayer === "lightning" || root.activeLayer === "fires"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#ffffc9" }
                        GradientStop { position: 0.25; color: "#fed471" }
                        GradientStop { position: 0.50; color: "#fd8e3c" }
                        GradientStop { position: 0.75; color: "#e41d1c" }
                        GradientStop { position: 1.00; color: "#8b0026" }
                    }
                }

                // EUMETSAT Storm Cells (RDT) — renders red convective cell outlines (#ff0000)
                RowLayout {
                    visible: root.activeLayer === "storms"
                    Layout.fillWidth: true
                    spacing: 8
                    Rectangle {
                        Layout.preferredWidth: 26
                        Layout.preferredHeight: 12
                        radius: 3
                        color: "transparent"
                        border.color: "#ff0000"
                        border.width: 2.5
                    }
                    QQC2.Label {
                        text: "Active convective storm cell outline"
                        font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                        opacity: 0.85
                    }
                }

                // NOAA NWS Watches / Warnings / Advisories categorical chips
                RowLayout {
                    visible: root.activeLayer === "us_alerts"
                    Layout.fillWidth: true
                    spacing: 4
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 4; color: "#38bdf8" }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 4; color: "#facc15" }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 4; color: "#ef4444" }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 4; color: "#d946ef" }
                }

                // Wind Streamlines gradient (Open-Meteo animated particles)
                Rectangle {
                    visible: root.activeLayer === "wind"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "#7dd3fc" }
                        GradientStop { position: 0.25; color: "#4ade80" }
                        GradientStop { position: 0.50; color: "#facc15" }
                        GradientStop { position: 0.75; color: "#fb923c" }
                        GradientStop { position: 1.0; color: "#f472b6" }
                    }
                }

                // MSC GeoMet GDPS 15km Wind Gusts official gradient (15..63+ kt = 28..117+ km/h)
                Rectangle {
                    visible: root.activeLayer === "gusts"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#cbe4fe" }
                        GradientStop { position: 0.18; color: "#97fa97" }
                        GradientStop { position: 0.34; color: "#fefdcb" }
                        GradientStop { position: 0.50; color: "#fecb0f" }
                        GradientStop { position: 0.66; color: "#fe9833" }
                        GradientStop { position: 0.80; color: "#ff0000" }
                        GradientStop { position: 0.92; color: "#b300b3" }
                        GradientStop { position: 1.00; color: "#111111" }
                    }
                }

                // MSC GeoMet GDPS 15km 2m Air Temperature official gradient (-40..+40 °C)
                Rectangle {
                    visible: root.activeLayer === "temp"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#00008a" }
                        GradientStop { position: 0.13; color: "#0000db" }
                        GradientStop { position: 0.25; color: "#0081fd" }
                        GradientStop { position: 0.38; color: "#2cf995" }
                        GradientStop { position: 0.50; color: "#bafd43" }
                        GradientStop { position: 0.63; color: "#fdb200" }
                        GradientStop { position: 0.75; color: "#f92500" }
                        GradientStop { position: 0.88; color: "#a40000" }
                        GradientStop { position: 1.00; color: "#6d0000" }
                    }
                }

                // MSC GeoMet GDPS 15km Sea-Level Pressure official gradient (940..1080 hPa)
                Rectangle {
                    visible: root.activeLayer === "pressure"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#000086" }
                        GradientStop { position: 0.13; color: "#0000be" }
                        GradientStop { position: 0.25; color: "#0043ef" }
                        GradientStop { position: 0.38; color: "#13baea" }
                        GradientStop { position: 0.50; color: "#7ffd7f" }
                        GradientStop { position: 0.63; color: "#e8c115" }
                        GradientStop { position: 0.75; color: "#f14800" }
                        GradientStop { position: 0.88; color: "#c20000" }
                        GradientStop { position: 1.00; color: "#950000" }
                    }
                }

                // MSC GeoMet GDPS 15km Hourly Snowfall official gradient (0.1..100+ cm)
                Rectangle {
                    visible: root.activeLayer === "snow"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#00009e" }
                        GradientStop { position: 0.13; color: "#000ae1" }
                        GradientStop { position: 0.25; color: "#0082fd" }
                        GradientStop { position: 0.38; color: "#28f3d5" }
                        GradientStop { position: 0.50; color: "#a3fd5a" }
                        GradientStop { position: 0.63; color: "#f8ce05" }
                        GradientStop { position: 0.75; color: "#fd4f00" }
                        GradientStop { position: 0.88; color: "#d00300" }
                        GradientStop { position: 1.00; color: "#9e0000" }
                    }
                }

                // MSC GeoMet GDPS 15km Total Cloud Cover official gradient (0..100%)
                Rectangle {
                    visible: root.activeLayer === "clouds"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    border.color: Qt.alpha(Kirigami.Theme.textColor, 0.2)
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#202020" }
                        GradientStop { position: 0.25; color: "#4e4e4e" }
                        GradientStop { position: 0.50; color: "#868686" }
                        GradientStop { position: 0.75; color: "#c6c6c6" }
                        GradientStop { position: 1.00; color: "#f5f5f5" }
                    }
                }

                // MSC GeoMet GDPS 15km 2m Relative Humidity official gradient (0..100%)
                Rectangle {
                    visible: root.activeLayer === "humidity"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#e5e7eb" }
                        GradientStop { position: 0.13; color: "#0000b5" }
                        GradientStop { position: 0.25; color: "#0049fd" }
                        GradientStop { position: 0.38; color: "#04fcfa" }
                        GradientStop { position: 0.50; color: "#98fd65" }
                        GradientStop { position: 0.63; color: "#fdcc00" }
                        GradientStop { position: 0.75; color: "#fd3a00" }
                        GradientStop { position: 0.88; color: "#b30000" }
                        GradientStop { position: 1.00; color: "#740000" }
                    }
                }

                // MSC GeoMet GDPS 15km UV Index official gradient (1..21)
                Rectangle {
                    visible: root.activeLayer === "uv"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#96d600" }
                        GradientStop { position: 0.13; color: "#f6e948" }
                        GradientStop { position: 0.25; color: "#eba054" }
                        GradientStop { position: 0.38; color: "#d9291c" }
                        GradientStop { position: 0.50; color: "#4b1e87" }
                        GradientStop { position: 0.63; color: "#8f63cc" }
                        GradientStop { position: 0.75; color: "#d4a7fe" }
                        GradientStop { position: 0.88; color: "#fed5fe" }
                        GradientStop { position: 1.00; color: "#fefefe" }
                    }
                }

                // WAQI Air Quality gradient (US EPA AQI)
                Rectangle {
                    visible: root.activeLayer === "aqi"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "#22c55e" }
                        GradientStop { position: 0.3; color: "#facc15" }
                        GradientStop { position: 0.6; color: "#f97316" }
                        GradientStop { position: 0.82; color: "#ef4444" }
                        GradientStop { position: 1.0; color: "#9333ea" }
                    }
                }

                // European Pollen gradient (matches POLLEN_STOPS in moving_map.js)
                Rectangle {
                    visible: root.activeLayer === "pollen"
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#86efac" }
                        GradientStop { position: 0.33; color: "#facc15" }
                        GradientStop { position: 0.67; color: "#f97316" }
                        GradientStop { position: 1.00; color: "#dc2626" }
                    }
                }

                // Dust Plumes legend: EUMETSAT MTG Dust RGB is categorical (4 discrete color chips),
                // while NASA MODIS AOD outside the MTG disk is a continuous optical-depth ramp.
                RowLayout {
                    visible: root.activeLayer === "dust" && legendCard.inEumetsatDisk
                    Layout.fillWidth: true
                    spacing: 4
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 4; color: "#0d9488" }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 4; color: "#65a30d" }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 4; color: "#991b1b" }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 4; color: "#ec4899" }
                }
                Rectangle {
                    visible: root.activeLayer === "dust" && !legendCard.inEumetsatDisk
                    Layout.fillWidth: true; Layout.preferredHeight: 10; radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#fffdcd" }
                        GradientStop { position: 0.25; color: "#ffcd50" }
                        GradientStop { position: 0.50; color: "#ff731e" }
                        GradientStop { position: 0.75; color: "#e3110b" }
                        GradientStop { position: 1.00; color: "#7d000e" }
                    }
                }

                // Scale labels row
                RowLayout {
                    visible: root.activeLayer !== "storms"
                    Layout.fillWidth: true
                    spacing: 4

                    Repeater {
                        id: scaleRepeater
                        model: {
                            const imp = legendCard.imperial
                            switch (root.activeLayer) {
                            case "satellite": return ["Clear/Warm", "Mid Cloud", "Cold Tops"]
                            case "lightning": return ["1", "5", "10", "15", "20+"]
                            case "storms": return []
                            case "us_alerts": return ["Advisory", "Watch", "Warning", "Extreme"]
                            case "fires": return ["0", "50", "100", "150", "200", "255+"]
                            case "wind": return imp ? ["0", "8", "16", "27", "40+"] : ["0", "13", "25", "43", "65+"]
                            case "gusts": return imp ? ["17", "29", "46", "63", "72+"] : ["28", "46", "74", "102", "117+"]
                            case "temp": return imp ? ["-40°", "-4°", "32°", "68°", "104°"] : ["-40°", "-20°", "0°", "20°", "40°"]
                            case "pressure": return ["940 L", "975", "1010", "1045", "1080 H"]
                            case "clouds": return ["0%", "25%", "50%", "75%", "100%"]
                            case "precip": return imp ? ["0.001", "0.004", "0.02", "0.2", "0.8", "2+"] : ["0.01", "0.1", "0.5", "5", "20", "50+"]
                            case "snow": return imp ? ["0.04", "0.4", "2", "4", "10", "40+"] : ["0.1", "1", "5", "10", "25", "100+"]
                            case "humidity": return ["0%", "25%", "50%", "75%", "100%"]
                            case "uv": return ["1", "5", "9", "13", "17", "21"]
                            case "aqi": return ["0 Good", "50 Mod", "100 USG", "150 Unh", "200+ Haz"]
                            case "dust": return legendCard.inEumetsatDisk
                                ? ["Clear/Low", "Cirrus", "High Cloud", "Dust Plume"]
                                : ["0.0", "0.2", "0.4", "0.6", "1.0+"]
                            case "pollen": return ["Low", "Mod", "High", "V.High"]
                            default:
                                switch (legendCard.radarSource) {
                                case "eumetsat_rain":
                                    return imp ? ["0", "0.4", "0.8", "1.2", "1.6", "2.0+"]
                                               : ["0", "10", "20", "30", "40", "50+"]
                                case "dwd_eu":
                                    return imp ? ["0.01", "0.04", "0.2", "0.6", "1.8", "6+"]
                                               : ["0.1", "1", "5", "15", "45", "150+"]
                                case "geomet_ca":
                                    return imp ? ["0.01", "0.08", "0.3", "1.0", "2.5", "8+"]
                                               : ["0.1", "2", "8", "24", "64", "200+"]
                                case "nexrad":
                                    return ["10", "25", "40", "50", "65+"]
                                default:
                                    return ["Light", "Mod", "Heavy", "Intense", "Hail"]
                                }
                            }
                        }

                        delegate: QQC2.Label {
                            required property int index
                            required property string modelData
                            Layout.fillWidth: true
                            horizontalAlignment: index === 0 ? Text.AlignLeft
                                : (index === scaleRepeater.count - 1 ? Text.AlignRight : Text.AlignHCenter)
                            text: modelData
                            font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                            opacity: 0.8
                        }
                    }
                }

                // Grid loading status integrated cleanly inside legend
                RowLayout {
                    visible: controller.gridLoading && root.isGridLayer
                    Layout.fillWidth: true
                    spacing: 6
                    QQC2.BusyIndicator {
                        running: visible
                        Layout.preferredWidth: 14
                        Layout.preferredHeight: 14
                    }
                    QQC2.Label {
                        text: root.activeLayerKind === "aqGrid"
                            ? "Updating Open-Meteo Air Quality grid..."
                            : "Updating Open-Meteo forecast grid..."
                        font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                        opacity: 0.75
                    }
                }
            }
        }

        // Prominent Rate-Limit (HTTP 429) Indicator Banner
        Kirigami.InlineMessage {
            id: rateLimitBanner
            visible: root.isRadarLayer && root.controller && root.controller.radarModel && root.controller.radarModel.rateLimited
            anchors.bottom: radarBar.top
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottomMargin: Kirigami.Units.smallSpacing
            width: Math.min(parent.width - 32, 680)
            z: 25
            type: Kirigami.MessageType.Warning
            text: root.controller && root.controller.radarModel ? root.controller.radarModel.rateLimitMessage : ""
            actions: [
                Kirigami.Action {
                    text: root.controller ? root.controller.fallbackRadarLabel : ""
                    icon.name: "globe"
                    visible: root.controller && root.controller.fallbackRadarSource !== ""
                    onTriggered: root.controller.setRadarSourceForActiveCity(root.controller.fallbackRadarSource)
                }
            ]
        }

        // Visual Frame Download Progress Pill when motion/animation is active
        Rectangle {
            id: frameProgressPill
            readonly property bool activeTileAnim: root.useWebMovingMap && (root.isRadarLayer || root.isOverlayLayer)
                && webMap.animationPlaying && webMap.framesTotalCount > 1
            property bool showReadyBrief: false

            Timer {
                id: readyHideTimer
                interval: 2200
                repeat: false
                onTriggered: frameProgressPill.showReadyBrief = false
            }

            Connections {
                target: webMap
                function onFramesRemainingCountChanged() {
                    if (frameProgressPill.activeTileAnim && webMap.framesRemainingCount === 0 && webMap.framesTotalCount > 1) {
                        frameProgressPill.showReadyBrief = true
                        readyHideTimer.restart()
                    } else if (webMap.framesRemainingCount > 0) {
                        frameProgressPill.showReadyBrief = false
                        readyHideTimer.stop()
                    }
                }
                function onAnimationPlayingChanged() {
                    if (!webMap.animationPlaying) {
                        frameProgressPill.showReadyBrief = false
                        readyHideTimer.stop()
                    }
                }
            }

            visible: activeTileAnim && (webMap.framesRemainingCount > 0 || showReadyBrief)
            anchors.bottom: root.isRadarLayer ? radarBar.top : overlayBar.top
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottomMargin: rateLimitBanner.visible ? (rateLimitBanner.height + Kirigami.Units.largeSpacing) : Kirigami.Units.smallSpacing
            z: 24
            radius: 9
            color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.94)
            border.color: webMap.framesRemainingCount === 0
                ? Qt.alpha(Kirigami.Theme.positiveTextColor, 0.5)
                : Qt.alpha(Kirigami.Theme.highlightColor, 0.45)
            implicitWidth: Math.min(parent.width - 32, Math.max(290, fpLayout.implicitWidth + 24))
            implicitHeight: fpLayout.implicitHeight + 12

            ColumnLayout {
                id: fpLayout
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                anchors.topMargin: 6
                anchors.bottomMargin: 6
                spacing: 4

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    QQC2.BusyIndicator {
                        visible: webMap.framesRemainingCount > 0
                        running: visible
                        Layout.preferredWidth: 14
                        Layout.preferredHeight: 14
                    }

                    Kirigami.Icon {
                        visible: webMap.framesRemainingCount === 0
                        source: "checkmark"
                        color: Kirigami.Theme.positiveTextColor
                        Layout.preferredWidth: 14
                        Layout.preferredHeight: 14
                    }

                    QQC2.Label {
                        Layout.fillWidth: true
                        text: webMap.framesRemainingCount > 0
                            ? ("Downloading frames: " + webMap.framesLoadedCount + " / " + webMap.framesTotalCount
                               + " (" + webMap.framesRemainingCount + " left)")
                            : ("All " + webMap.framesTotalCount + " frames cached — smooth playback")
                        font.bold: true
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                    }
                }

                QQC2.ProgressBar {
                    visible: webMap.framesRemainingCount > 0
                    Layout.fillWidth: true
                    from: 0
                    to: Math.max(1, webMap.framesTotalCount)
                    value: webMap.framesLoadedCount
                }
            }
        }

        // Bottom Floating Controls: Radar timeline OR Overlay timeline OR 24h Forecast timeline
        RadarTimelineBar {
            id: radarBar
            visible: root.isRadarLayer
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottomMargin: Kirigami.Units.largeSpacing * 1.5
            width: Math.min(parent.width - 32, 680)
            z: 20
            controller: root.controller
        }

        Rectangle {
            id: overlayBar
            visible: root.isOverlayLayer && root.useWebMovingMap
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottomMargin: Kirigami.Units.largeSpacing * 1.5
            width: Math.min(parent.width - 32, 680)
            implicitHeight: ovBarLayout.implicitHeight + 16
            z: 20
            radius: 10
            color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.92)
            border.color: Qt.alpha(Kirigami.Theme.textColor, 0.16)

            ColumnLayout {
                id: ovBarLayout
                anchors.fill: parent
                anchors.margins: 10
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    QQC2.ToolButton {
                        icon.name: "media-skip-backward"
                        enabled: root.overlayFramesList.length > 1
                        onClicked: {
                            root.overlayPlaying = false
                            const n = root.overlayFramesList.length
                            if (n > 1) root.overlayFrameIndex = (root.overlayFrameIndex - 1 + n) % n
                        }
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.text: "Previous frame"
                    }

                    QQC2.ToolButton {
                        icon.name: root.overlayPlaying ? "media-playback-pause" : "media-playback-start"
                        enabled: root.overlayFramesList.length > 1
                        onClicked: root.overlayPlaying = !root.overlayPlaying
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.text: root.overlayPlaying ? "Pause animation" : "Play animation"
                    }

                    QQC2.ToolButton {
                        icon.name: "media-skip-forward"
                        enabled: root.overlayFramesList.length > 1
                        onClicked: {
                            root.overlayPlaying = false
                            const n = root.overlayFramesList.length
                            if (n > 1) root.overlayFrameIndex = (root.overlayFrameIndex + 1) % n
                        }
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.text: "Next frame"
                    }

                    QQC2.ToolButton {
                        text: root.playbackSpeedLabel()
                        enabled: root.overlayFramesList.length > 1
                        font.bold: true
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        onClicked: root.cyclePlaybackSpeed()
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.text: "Cycle playback speed (0.5× / 1× / 2×)"
                    }

                    QQC2.Slider {
                        Layout.fillWidth: true
                        from: 0
                        to: Math.max(1, root.overlayFramesList.length - 1)
                        stepSize: 1
                        snapMode: QQC2.Slider.SnapAlways
                        enabled: root.overlayFramesList.length > 1
                        value: root.overlayFrameIndex
                        onMoved: root.overlayFrameIndex = Math.round(value)
                    }

                    Rectangle {
                        radius: 5
                        color: Qt.alpha(Kirigami.Theme.highlightColor, 0.18)
                        implicitWidth: ovTsLabel.implicitWidth + 14
                        implicitHeight: ovTsLabel.implicitHeight + 6

                        QQC2.Label {
                            id: ovTsLabel
                            anchors.centerIn: parent
                            text: root.overlayFramesList && root.overlayFrameIndex < root.overlayFramesList.length
                                ? root.overlayFramesList[root.overlayFrameIndex].label : "Live"
                            font.bold: true
                            font.pointSize: Kirigami.Theme.smallFont.pointSize
                        }
                    }

                    QQC2.ToolButton {
                        icon.name: "view-refresh"
                        onClicked: {
                            root.overlayFramesList = root.controller.overlayFramesForLayer(root.activeLayer)
                            root.overlayFrameIndex = root.isForecastOverlay(root.activeLayer)
                                ? 0 : Math.max(0, root.overlayFramesList.length - 1)
                        }
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.text: "Refresh frames"
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    QQC2.Label {
                        text: {
                            if (!root.controller) return ""
                            const _owm = root.controller.settings ? root.controller.settings.useOwmMapOverlays : false
                            const _frames = root.overlayFramesList
                            const src = root.controller.overlayAttributionForLayer(root.activeLayer)
                            const base = root.controller.basemapAttribution(webMap.isDarkUi)
                            return src ? (src + " • " + base) : base
                        }
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.8
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    QQC2.Label {
                        text: "Opacity"
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.75
                    }

                    QQC2.Slider {
                        implicitWidth: 90
                        from: 0.25
                        to: 1.0
                        value: root.forecastOpacity
                        onMoved: {
                            root.forecastOpacity = value
                            if (root.controller && root.controller.settings) {
                                root.controller.settings.lastMapOpacity = value
                            }
                        }
                    }
                }
            }
        }

        Rectangle {
            visible: root.isGridLayer && root.useWebMovingMap
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottomMargin: Kirigami.Units.largeSpacing * 1.5
            width: Math.min(parent.width - 32, 680)
            implicitHeight: fcBarLayout.implicitHeight + 16
            z: 20
            radius: 10
            color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.92)
            border.color: Qt.alpha(Kirigami.Theme.textColor, 0.16)

            ColumnLayout {
                id: fcBarLayout
                anchors.fill: parent
                anchors.margins: 10
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    QQC2.ToolButton {
                        icon.name: "media-skip-backward"
                        onClicked: {
                            root.forecastPlaying = false
                            const total = Math.max(1, root.forecastTimestamps.length || 24)
                            root.forecastFrameIndex = (root.forecastFrameIndex - 1 + total) % total
                        }
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.text: "Previous hour"
                    }

                    QQC2.ToolButton {
                        icon.name: root.forecastPlaying ? "media-playback-pause" : "media-playback-start"
                        onClicked: root.forecastPlaying = !root.forecastPlaying
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.text: root.forecastPlaying ? "Pause forecast loop" : "Play forecast loop"
                    }

                    QQC2.ToolButton {
                        icon.name: "media-skip-forward"
                        onClicked: {
                            root.forecastPlaying = false
                            const total = Math.max(1, root.forecastTimestamps.length || 24)
                            root.forecastFrameIndex = (root.forecastFrameIndex + 1) % total
                        }
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.text: "Next hour"
                    }

                    QQC2.ToolButton {
                        text: root.playbackSpeedLabel()
                        font.bold: true
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        onClicked: root.cyclePlaybackSpeed()
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.text: "Cycle playback speed (0.5× / 1× / 2×)"
                    }

                    QQC2.Slider {
                        Layout.fillWidth: true
                        from: 0
                        to: 23
                        stepSize: 1
                        snapMode: QQC2.Slider.SnapAlways
                        value: root.forecastFrameIndex
                        onMoved: root.forecastFrameIndex = Math.round(value)
                    }

                    Rectangle {
                        radius: 5
                        color: Qt.alpha(Kirigami.Theme.highlightColor, 0.18)
                        implicitWidth: fcTsLabel.implicitWidth + 14
                        implicitHeight: fcTsLabel.implicitHeight + 6

                        QQC2.Label {
                            id: fcTsLabel
                            anchors.centerIn: parent
                            text: root.formattedForecastTime()
                            font.bold: true
                            font.pointSize: Kirigami.Theme.smallFont.pointSize
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    QQC2.Label {
                        text: {
                            const src = root.activeLayerKind === "aqGrid"
                                ? "Open-Meteo CAMS 24-Hour Air Quality Forecast"
                                : "Open-Meteo 24-Hour Atmospheric Forecast"
                            const base = root.controller ? root.controller.basemapAttribution(webMap.isDarkUi) : ""
                            return base ? (src + " • " + base) : src
                        }
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.8
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    QQC2.Label {
                        text: "Opacity"
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.75
                    }

                    QQC2.Slider {
                        implicitWidth: 90
                        from: 0.2
                        to: 1.0
                        value: root.forecastOpacity
                        onMoved: {
                            root.forecastOpacity = value
                            if (root.controller && root.controller.settings) {
                                root.controller.settings.lastMapOpacity = value
                            }
                        }
                    }
                }
            }
        }
    }
}
