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
    property string gridErrorMessage: ""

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
            controller.radarModel.togglePlayback()
        } else if (isOverlayLayer && overlayFramesList.length > 1) {
            overlayPlaying = !overlayPlaying
        } else if (isGridLayer) {
            forecastPlaying = !forecastPlaying
        }
    }

    function stepActiveLayerFrame(delta) {
        if (isRadarLayer && controller && controller.radarModel) {
            controller.radarModel.playing = false
            const total = Math.max(1, controller.radarModel.count)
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
        if (!list || list.length === 0) return
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === activeLayer) {
                if (activeLayerKind === "overlay" && controller) {
                    overlayFramesList = controller.overlayFramesForLayer(activeLayer)
                    overlayFrameIndex = isForecastOverlay(activeLayer) ? 0 : Math.max(0, overlayFramesList.length - 1)
                }
                return
            }
        }
        selectLayer("radar", "radar")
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
            root.gridErrorMessage = ""
            if (gridData && gridData.timestamps) {
                root.forecastTimestamps = gridData.timestamps
            }
        }
        function onAirQualityGridReady(gridData) {
            root.gridErrorMessage = ""
            if (gridData && gridData.timestamps) {
                root.forecastTimestamps = gridData.timestamps
            }
        }
        function onGridError(error) {
            root.gridErrorMessage = error || ""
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

        // Top Floating Region-Aware Scrollable Layer Strip
        SurfaceCard {
            id: layerBar
            floating: true
            fillAlpha: 0.92
            borderAlpha: 0.16
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.topMargin: Kirigami.Units.largeSpacing
            anchors.leftMargin: Kirigami.Units.largeSpacing
            anchors.rightMargin: Kirigami.Units.largeSpacing
            z: 20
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

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    ListView {
                        id: layerStrip
                        anchors.fill: parent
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
                            duration: ThemeTokens.animDuration(180)
                            easing.type: Easing.OutCubic
                        }

                        delegate: QQC2.ToolButton {
                            id: layerChip
                            required property var modelData
                            height: layerStrip.height
                            leftPadding: 10
                            rightPadding: 10
                            topPadding: 4
                            bottomPadding: 4
                            checkable: true
                            checked: root.activeLayer === modelData.id
                            enabled: root.useWebMovingMap || !modelData.requiresWeb
                            Accessible.name: modelData.label
                            onClicked: root.selectLayer(modelData.id, modelData.kind, true)

                            contentItem: RowLayout {
                                spacing: 6
                                Kirigami.Icon {
                                    source: layerChip.modelData.iconSource || layerChip.modelData.icon || ""
                                    isMask: Boolean(layerChip.modelData.iconSource)
                                    color: layerChip.checked
                                        ? Kirigami.Theme.highlightColor
                                        : Kirigami.Theme.textColor
                                    implicitWidth: 18
                                    implicitHeight: 18
                                    Layout.alignment: Qt.AlignVCenter
                                }
                                QQC2.Label {
                                    text: layerChip.modelData.label
                                    color: layerChip.checked
                                        ? Kirigami.Theme.highlightColor
                                        : Kirigami.Theme.textColor
                                    font.bold: layerChip.checked
                                    Layout.alignment: Qt.AlignVCenter
                                }
                            }
                        }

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

                    // Smooth left/right edge fade masks so scrolled chips never hard-clip mid-word
                    Rectangle {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: 24
                        z: 2
                        visible: layerStrip.contentX > 2
                        enabled: false
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0.0; color: ThemeTokens.floatingFill(0.95) }
                            GradientStop { position: 1.0; color: "transparent" }
                        }
                    }

                    Rectangle {
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: 24
                        z: 2
                        visible: layerStrip.contentWidth > layerStrip.width + 2
                                 && layerStrip.contentX < layerStrip.contentWidth - layerStrip.width - 2
                        enabled: false
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0.0; color: "transparent" }
                            GradientStop { position: 1.0; color: ThemeTokens.floatingFill(0.95) }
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

        // Floating Zoom Controls for WebMovingMap
        ColumnLayout {
            visible: root.useWebMovingMap
            anchors.top: layerBar.bottom
            anchors.right: parent.right
            anchors.topMargin: Kirigami.Units.smallSpacing
            anchors.rightMargin: Kirigami.Units.largeSpacing
            spacing: 4
            z: 20

            Repeater {
                model: [
                    { glyph: "+", tip: "Zoom in", action: "in" },
                    { glyph: "−", tip: "Zoom out", action: "out" },
                    { glyph: "", icon: "mark-location", tip: "Center on active city", action: "center" }
                ]
                delegate: QQC2.ToolButton {
                    required property var modelData
                    Layout.preferredWidth: 34
                    Layout.preferredHeight: 34
                    padding: 0
                    onClicked: {
                        if (modelData.action === "in") webMap.zoomIn()
                        else if (modelData.action === "out") webMap.zoomOut()
                        else webMap.recenter()
                    }
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.text: modelData.tip
                    contentItem: Item {
                        QQC2.Label {
                            visible: modelData.glyph !== ""
                            anchors.centerIn: parent
                            text: modelData.glyph
                            font.bold: true
                            font.pixelSize: 18
                            color: Kirigami.Theme.textColor
                        }
                        Kirigami.Icon {
                            visible: Boolean(modelData.icon)
                            anchors.centerIn: parent
                            source: modelData.icon || ""
                            implicitWidth: 18
                            implicitHeight: 18
                        }
                    }
                    background: Rectangle {
                        radius: 7
                        color: ThemeTokens.floatingFill(0.92)
                        border.color: ThemeTokens.subtleBorder(0.22)
                    }
                }
            }
        }

        // Dynamic Meteorological Color Legend (data-driven via MapLayerCatalog)
        MapLegendCard {
            id: legendCard
            visible: root.useWebMovingMap
            anchors.top: layerBar.bottom
            anchors.left: parent.left
            anchors.topMargin: Kirigami.Units.smallSpacing
            anchors.leftMargin: Kirigami.Units.largeSpacing
            z: 20
            controller: root.controller
            layerId: root.activeLayer
            showGridLoading: root.controller && root.controller.gridLoading && root.isGridLayer
            gridLoadingText: root.activeLayerKind === "aqGrid"
                ? "Updating Open-Meteo Air Quality grid..."
                : "Updating Open-Meteo forecast grid..."
        }

        // Click-anywhere Pin & Inspect Weather Readout Card
        MapInspectCard {
            id: inspectCard
            visible: root.useWebMovingMap && Boolean(pt) && (pt.loading === true || pt.valid === true || Boolean(pt.error && pt.error.length > 0))
            anchors.top: legendCard.bottom
            anchors.left: parent.left
            anchors.topMargin: Kirigami.Units.smallSpacing
            anchors.leftMargin: Kirigami.Units.largeSpacing
            z: 22
            controller: root.controller
            onDismissRequested: {
                if (root.controller) {
                    root.controller.clearInspectPoint()
                }
                webMap.clearInspectPin()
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

        // Open-Meteo Grid Error Banner (Wind / Pollen)
        Kirigami.InlineMessage {
            id: gridErrorBanner
            visible: root.isGridLayer && root.gridErrorMessage !== ""
            anchors.bottom: forecastBar.top
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottomMargin: Kirigami.Units.smallSpacing
            width: Math.min(parent.width - 32, 680)
            z: 25
            type: Kirigami.MessageType.Warning
            showCloseButton: true
            text: root.gridErrorMessage
            onVisibleChanged: if (!visible && root.isGridLayer) root.gridErrorMessage = ""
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
            color: ThemeTokens.floatingFill(0.94)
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

        // Bottom Floating Controls: Radar OR Overlay OR Grid timeline (all backed by MapTimelineBar)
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

        MapTimelineBar {
            id: overlayBar
            visible: root.isOverlayLayer && root.useWebMovingMap
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottomMargin: Kirigami.Units.largeSpacing * 1.5
            width: Math.min(parent.width - 32, 680)
            z: 20

            frameCount: root.overlayFramesList.length
            currentIndex: root.overlayFrameIndex
            playing: root.overlayPlaying
            speedLabel: root.playbackSpeedLabel()
            timestampText: root.overlayFramesList && root.overlayFrameIndex < root.overlayFramesList.length
                ? root.overlayFramesList[root.overlayFrameIndex].label : "Live"
            attributionText: {
                if (!root.controller) return ""
                const _owm = root.controller.settings ? root.controller.settings.useOwmMapOverlays : false
                const _frames = root.overlayFramesList
                const src = root.controller.overlayAttributionForLayer(root.activeLayer)
                const base = root.controller.basemapAttribution(webMap.isDarkUi)
                return src ? (src + " • " + base) : base
            }
            opacityMin: 0.25
            opacityValue: root.forecastOpacity

            onStepBackwardRequested: root.stepActiveLayerFrame(-1)
            onTogglePlayRequested: root.overlayPlaying = !root.overlayPlaying
            onStepForwardRequested: root.stepActiveLayerFrame(1)
            onCycleSpeedRequested: root.cyclePlaybackSpeed()
            onFrameScrubbed: (idx) => root.overlayFrameIndex = idx
            onRefreshRequested: {
                root.overlayFramesList = root.controller.overlayFramesForLayer(root.activeLayer)
                root.overlayFrameIndex = root.isForecastOverlay(root.activeLayer)
                    ? 0 : Math.max(0, root.overlayFramesList.length - 1)
            }
            onOpacityScrubbed: (val) => {
                root.forecastOpacity = val
                if (root.controller && root.controller.settings) {
                    root.controller.settings.lastMapOpacity = val
                }
            }
        }

        MapTimelineBar {
            id: forecastBar
            visible: root.isGridLayer && root.useWebMovingMap
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottomMargin: Kirigami.Units.largeSpacing * 1.5
            width: Math.min(parent.width - 32, 680)
            z: 20

            frameCount: Math.max(24, root.forecastTimestamps.length)
            currentIndex: root.forecastFrameIndex
            playing: root.forecastPlaying
            speedLabel: root.playbackSpeedLabel()
            timestampText: root.formattedForecastTime()
            showRefreshButton: false
            attributionText: {
                const src = root.activeLayerKind === "aqGrid"
                    ? "Open-Meteo CAMS 24-Hour Air Quality Forecast"
                    : "Open-Meteo 24-Hour Atmospheric Forecast"
                const base = root.controller ? root.controller.basemapAttribution(webMap.isDarkUi) : ""
                return base ? (src + " • " + base) : src
            }
            opacityValue: root.forecastOpacity

            onStepBackwardRequested: root.stepActiveLayerFrame(-1)
            onTogglePlayRequested: root.forecastPlaying = !root.forecastPlaying
            onStepForwardRequested: root.stepActiveLayerFrame(1)
            onCycleSpeedRequested: root.cyclePlaybackSpeed()
            onFrameScrubbed: (idx) => root.forecastFrameIndex = idx
            onOpacityScrubbed: (val) => {
                root.forecastOpacity = val
                if (root.controller && root.controller.settings) {
                    root.controller.settings.lastMapOpacity = val
                }
            }
        }
    }
}
