import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

Item {
    id: root

    required property WeatherController controller
    property double centerLat: 40.71427
    property double centerLon: -74.00597
    property double zoomLevel: 6.5
    property double minZoom: 2.0
    property double maxZoom: 13.0
    property bool showCityMarker: true
    property bool compactControls: false
    property bool showZoomControls: true
    property string layerId: "radar"
    property real topInset: 0

    property int overlayRefreshTick: 0

    readonly property bool isDarkUi: Kirigami.Theme.backgroundColor.hslLightness < 0.5
    readonly property string effectiveLayerId: {
        const req = root.layerId || "radar"
        if (req === "radar" || !root.controller) {
            return "radar"
        }
        const avail = root.controller.availableMapLayers
        if (avail && avail.length > 0) {
            for (let i = 0; i < avail.length; ++i) {
                if (avail[i].id === req) {
                    return req
                }
            }
            return "radar"
        }
        return req
    }
    readonly property bool isForecastOverlayLayer: effectiveLayerId === "snow" || effectiveLayerId === "precip"
        || effectiveLayerId === "pressure" || effectiveLayerId === "humidity"
        || effectiveLayerId === "temp" || effectiveLayerId === "clouds"
        || effectiveLayerId === "gusts" || effectiveLayerId === "uv"
    readonly property bool isCanvasGridLayer: effectiveLayerId === "wind" || effectiveLayerId === "pollen"
    readonly property var activeOverlayFrame: {
        // Bind to refresh tick, active location, and OWM toggle so tiles update automatically
        const _tick = root.overlayRefreshTick
        const _loc = root.controller ? root.controller.activeLocation : null
        const _owm = root.controller && root.controller.settings ? root.controller.settings.useOwmMapOverlays : false
        if (!root.controller || root.effectiveLayerId === "radar" || root.isCanvasGridLayer) {
            return null
        }
        const frames = root.controller.overlayFramesForLayer(root.effectiveLayerId)
        if (!frames || frames.length === 0) {
            return null
        }
        const idx = root.isForecastOverlayLayer ? 0 : (frames.length - 1)
        return frames[idx]
    }

    readonly property string basemapTpl: controller ? controller.basemapUrlTemplate(isDarkUi) : ""
    readonly property string basemapOverlayTpl: controller ? controller.basemapOverlayUrlTemplate(isDarkUi) : ""
    readonly property string radarTpl: {
        if (root.effectiveLayerId === "radar") {
            return controller && controller.radarModel ? controller.radarModel.currentTileUrlTemplate : ""
        }
        if (root.activeOverlayFrame && root.activeOverlayFrame.tileUrlTemplate) {
            return root.activeOverlayFrame.tileUrlTemplate
        }
        return ""
    }
    readonly property var extraOverlayTpls: {
        if (root.effectiveLayerId !== "radar" && root.activeOverlayFrame && root.activeOverlayFrame.extraTileUrlTemplates) {
            return root.activeOverlayFrame.extraTileUrlTemplates
        }
        return []
    }
    readonly property int radarMaxZoom: {
        if (root.effectiveLayerId === "radar") {
            return controller && controller.radarModel ? controller.radarModel.currentMaxNativeZoom : 7
        }
        if (root.activeOverlayFrame && root.activeOverlayFrame.maxNativeZoom) {
            return root.activeOverlayFrame.maxNativeZoom
        }
        return 11
    }
    readonly property double radarOpacity: {
        if (root.effectiveLayerId === "radar") {
            return controller && controller.radarModel ? controller.radarModel.opacity : 0.72
        }
        return controller && controller.settings ? controller.settings.lastMapOpacity : 0.76
    }
    readonly property bool isSingleImageOverlay: root.radarTpl.indexOf("{bbox3857}") !== -1
        && root.radarTpl.indexOf("{width}") !== -1
        && root.radarTpl.indexOf("{height}") !== -1
    property var committedWmsSpec: ({})

    function refreshCommittedWmsSpec() {
        if (!visible || width <= 0 || height <= 0 || !isSingleImageOverlay) {
            return
        }
        committedWmsSpec = MapProjection.viewportWmsSpec(centerLat, centerLon, zoomLevel, width, height, 1024)
    }

    function scheduleWmsSpecRefresh() {
        if (!isSingleImageOverlay || !visible || width <= 0 || height <= 0) {
            return
        }
        if (!committedWmsSpec || !committedWmsSpec.bbox) {
            refreshCommittedWmsSpec()
        } else {
            wmsDebounceTimer.restart()
        }
    }

    Timer {
        id: wmsDebounceTimer
        interval: 180
        repeat: false
        onTriggered: root.refreshCommittedWmsSpec()
    }

    onCenterLatChanged: scheduleWmsSpecRefresh()
    onCenterLonChanged: scheduleWmsSpecRefresh()
    onZoomLevelChanged: scheduleWmsSpecRefresh()
    onWidthChanged: scheduleWmsSpecRefresh()
    onHeightChanged: scheduleWmsSpecRefresh()
    onVisibleChanged: scheduleWmsSpecRefresh()
    onIsSingleImageOverlayChanged: {
        if (isSingleImageOverlay) {
            refreshCommittedWmsSpec()
        }
    }

    readonly property var tiles: visible && width > 0 && height > 0
        ? MapProjection.visibleTiles(centerLat, centerLon, zoomLevel, width, height)
        : []

    readonly property point markerScreenPos: {
        if (!controller || !controller.activeLocation || width <= 0 || height <= 0) {
            return Qt.point(-100, -100)
        }
        const cPx = MapProjection.latLonToWorldPixel(centerLat, centerLon, zoomLevel)
        const mPx = MapProjection.latLonToWorldPixel(controller.activeLocation.latitude, controller.activeLocation.longitude, zoomLevel)
        return Qt.point(width * 0.5 + (mPx.x - cPx.x), height * 0.5 + (mPx.y - cPx.y))
    }

    clip: true

    function recenterOnActiveCity() {
        if (controller && controller.activeLocation && controller.activeLocation.name !== "") {
            centerLat = controller.activeLocation.latitude
            centerLon = controller.activeLocation.longitude
        }
    }

    function zoomAroundPoint(deltaZoom, anchorX, anchorY) {
        const nextZoom = Math.max(minZoom, Math.min(maxZoom, zoomLevel + deltaZoom))
        if (Math.abs(nextZoom - zoomLevel) < 0.001) {
            return
        }
        const centerPx = MapProjection.latLonToWorldPixel(centerLat, centerLon, zoomLevel)
        const anchorWorldX = centerPx.x + (anchorX - width * 0.5)
        const anchorWorldY = centerPx.y + (anchorY - height * 0.5)
        const anchorLatLon = MapProjection.worldPixelToLatLon(anchorWorldX, anchorWorldY, zoomLevel)

        zoomLevel = nextZoom

        const newAnchorPx = MapProjection.latLonToWorldPixel(anchorLatLon.x, anchorLatLon.y, zoomLevel)
        const newCenterPxX = newAnchorPx.x - (anchorX - width * 0.5)
        const newCenterPxY = newAnchorPx.y - (anchorY - height * 0.5)
        const newCenterLatLon = MapProjection.worldPixelToLatLon(newCenterPxX, newCenterPxY, zoomLevel)
        centerLat = newCenterLatLon.x
        centerLon = newCenterLatLon.y
    }

    Connections {
        target: root.controller
        function onActiveLocationChanged() {
            root.recenterOnActiveCity()
            root.overlayRefreshTick++
        }
        function onRadarSelectionChanged() {
            root.overlayRefreshTick++
        }
        function onPeriodicRefreshTriggered() {
            root.overlayRefreshTick++
        }
    }

    Component.onCompleted: recenterOnActiveCity()

    Rectangle {
        anchors.fill: parent
        color: root.isDarkUi ? "#141820" : "#dde5ee"
    }

    // Basemap tile layer
    Item {
        id: basemapLayer
        anchors.fill: parent

        Repeater {
            model: root.tiles
            delegate: Image {
                required property var modelData
                x: Math.floor(modelData.screenX)
                y: Math.floor(modelData.screenY)
                width: Math.ceil(modelData.tileSize) + 1
                height: Math.ceil(modelData.tileSize) + 1
                asynchronous: true
                cache: true
                smooth: true
                fillMode: Image.Stretch
                source: root.controller && root.basemapTpl !== ""
                    ? root.controller.tileImageUrl(root.basemapTpl, modelData.z, modelData.x, modelData.y, 16)
                    : ""
            }
        }
    }

    // Basemap reference labels overlay (for dark canvas / satellite)
    Item {
        id: basemapOverlayLayer
        anchors.fill: parent
        visible: root.basemapOverlayTpl !== ""

        Repeater {
            model: root.basemapOverlayTpl !== "" ? root.tiles : []
            delegate: Image {
                required property var modelData
                x: Math.floor(modelData.screenX)
                y: Math.floor(modelData.screenY)
                width: Math.ceil(modelData.tileSize) + 1
                height: Math.ceil(modelData.tileSize) + 1
                asynchronous: true
                cache: true
                smooth: true
                fillMode: Image.Stretch
                source: root.controller && root.basemapOverlayTpl !== ""
                    ? root.controller.tileImageUrl(root.basemapOverlayTpl, modelData.z, modelData.x, modelData.y, 16)
                    : ""
            }
        }
    }

    // Animated Radar overlay layer (double-buffered per tile to eliminate flicker during playback)
    Item {
        id: radarLayer
        anchors.fill: parent
        opacity: root.radarOpacity
        visible: root.radarTpl !== ""

        Repeater {
            model: !root.isSingleImageOverlay ? root.tiles : []
            delegate: Item {
                id: radarTile
                required property var modelData
                x: Math.floor(modelData.screenX)
                y: Math.floor(modelData.screenY)
                width: Math.ceil(modelData.tileSize) + 1
                height: Math.ceil(modelData.tileSize) + 1

                readonly property string targetSrc: root.controller && root.radarTpl !== ""
                    ? root.controller.tileImageUrl(root.radarTpl, modelData.z, modelData.x, modelData.y, root.radarMaxZoom)
                    : ""

                Image {
                    id: backBuffer
                    anchors.fill: parent
                    asynchronous: true
                    cache: true
                    smooth: true
                    fillMode: Image.Stretch
                }

                Image {
                    id: frontBuffer
                    anchors.fill: parent
                    asynchronous: true
                    cache: true
                    smooth: true
                    fillMode: Image.Stretch
                    source: radarTile.targetSrc
                    opacity: status === Image.Ready ? 1.0 : 0.0
                    onStatusChanged: {
                        if (status === Image.Ready) {
                            backBuffer.source = source
                        }
                    }
                }
            }
        }

        // Seamless single-image viewport WMS overlay (used for Pressure & Isobars contours)
        Item {
            visible: root.isSingleImageOverlay && Boolean(root.committedWmsSpec && root.committedWmsSpec.bbox)
            x: root.committedWmsSpec && root.committedWmsSpec.screenX !== undefined ? root.committedWmsSpec.screenX : 0
            y: root.committedWmsSpec && root.committedWmsSpec.screenY !== undefined ? root.committedWmsSpec.screenY : 0
            width: root.committedWmsSpec && root.committedWmsSpec.screenWidth !== undefined ? root.committedWmsSpec.screenWidth : parent.width
            height: root.committedWmsSpec && root.committedWmsSpec.screenHeight !== undefined ? root.committedWmsSpec.screenHeight : parent.height

            readonly property string targetSrc: root.isSingleImageOverlay && root.controller && root.committedWmsSpec && root.committedWmsSpec.bbox
                ? root.controller.wmsImageUrl(root.radarTpl, root.committedWmsSpec.bbox, root.committedWmsSpec.reqWidth, root.committedWmsSpec.reqHeight)
                : ""

            Image {
                id: wmsBackBuffer
                anchors.fill: parent
                asynchronous: true
                cache: true
                smooth: true
                fillMode: Image.Stretch
            }

            Image {
                id: wmsFrontBuffer
                anchors.fill: parent
                asynchronous: true
                cache: true
                smooth: true
                fillMode: Image.Stretch
                source: parent.targetSrc
                opacity: status === Image.Ready ? 1.0 : 0.0
                onStatusChanged: {
                    if (status === Image.Ready) {
                        wmsBackBuffer.source = source
                    }
                }
            }
        }
    }

    // Optional stacked overlay tiles (e.g., Pressure isobar contours & H/L centers)
    Repeater {
        model: root.extraOverlayTpls
        delegate: Item {
            id: extraLayerItem
            required property string modelData
            anchors.fill: parent
            opacity: Math.min(1.0, root.radarOpacity + 0.25)

            Repeater {
                model: !root.isSingleImageOverlay ? root.tiles : []
                delegate: Image {
                    required property var modelData
                    x: Math.floor(modelData.screenX)
                    y: Math.floor(modelData.screenY)
                    width: Math.ceil(modelData.tileSize) + 1
                    height: Math.ceil(modelData.tileSize) + 1
                    asynchronous: true
                    cache: true
                    smooth: true
                    fillMode: Image.Stretch
                    source: root.controller && extraLayerItem.modelData !== ""
                        ? root.controller.tileImageUrl(extraLayerItem.modelData, modelData.z, modelData.x, modelData.y, root.radarMaxZoom)
                        : ""
                }
            }

            Item {
                visible: root.isSingleImageOverlay && Boolean(root.committedWmsSpec && root.committedWmsSpec.bbox)
                x: root.committedWmsSpec && root.committedWmsSpec.screenX !== undefined ? root.committedWmsSpec.screenX : 0
                y: root.committedWmsSpec && root.committedWmsSpec.screenY !== undefined ? root.committedWmsSpec.screenY : 0
                width: root.committedWmsSpec && root.committedWmsSpec.screenWidth !== undefined ? root.committedWmsSpec.screenWidth : parent.width
                height: root.committedWmsSpec && root.committedWmsSpec.screenHeight !== undefined ? root.committedWmsSpec.screenHeight : parent.height

                readonly property string targetSrc: root.isSingleImageOverlay && root.controller && extraLayerItem.modelData !== "" && root.committedWmsSpec && root.committedWmsSpec.bbox
                    ? root.controller.wmsImageUrl(extraLayerItem.modelData, root.committedWmsSpec.bbox, root.committedWmsSpec.reqWidth, root.committedWmsSpec.reqHeight)
                    : ""

                Image {
                    id: extraWmsBack
                    anchors.fill: parent
                    asynchronous: true
                    cache: true
                    smooth: true
                    fillMode: Image.Stretch
                }

                Image {
                    id: extraWmsFront
                    anchors.fill: parent
                    asynchronous: true
                    cache: true
                    smooth: true
                    fillMode: Image.Stretch
                    source: parent.targetSrc
                    opacity: status === Image.Ready ? 1.0 : 0.0
                    onStatusChanged: {
                        if (status === Image.Ready) {
                            extraWmsBack.source = source
                        }
                    }
                }
            }
        }
    }

    // Secondary markers for other saved cities
    Repeater {
        model: root.showCityMarker && root.controller ? root.controller.savedCityPins : []
        delegate: Item {
            required property var modelData
            readonly property point pinPos: {
                if (!modelData || root.width <= 0 || root.height <= 0) {
                    return Qt.point(-100, -100)
                }
                const cPx = MapProjection.latLonToWorldPixel(root.centerLat, root.centerLon, root.zoomLevel)
                const mPx = MapProjection.latLonToWorldPixel(modelData.lat, modelData.lon, root.zoomLevel)
                return Qt.point(root.width * 0.5 + (mPx.x - cPx.x), root.height * 0.5 + (mPx.y - cPx.y))
            }
            visible: Boolean(modelData) && !modelData.isActive
                     && pinPos.x > -20 && pinPos.x < root.width + 20
                     && pinPos.y > -20 && pinPos.y < root.height + 20
            x: pinPos.x - 5
            y: pinPos.y - 5
            width: 10
            height: 10
            z: 4

            Rectangle {
                anchors.centerIn: parent
                width: 8
                height: 8
                radius: 4
                color: "#14b8a6"
                border.color: "#ffffff"
                border.width: 1.5
            }

            Rectangle {
                visible: !root.compactControls
                anchors.left: parent.right
                anchors.leftMargin: 4
                anchors.verticalCenter: parent.verticalCenter
                radius: 4
                color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.82)
                border.color: Qt.alpha(Kirigami.Theme.textColor, 0.18)
                implicitWidth: secPinLbl.implicitWidth + 10
                implicitHeight: secPinLbl.implicitHeight + 4
                QQC2.Label {
                    id: secPinLbl
                    anchors.centerIn: parent
                    text: modelData.tempShort
                        ? (modelData.name + " " + modelData.tempShort)
                        : (modelData.name || "")
                    font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                    font.bold: true
                }
            }
        }
    }

    // Active city marker pin
    Item {
        visible: root.showCityMarker && root.markerScreenPos.x > -20 && root.markerScreenPos.x < root.width + 20
                 && root.markerScreenPos.y > -20 && root.markerScreenPos.y < root.height + 20
        x: root.markerScreenPos.x - 10
        y: root.markerScreenPos.y - 10
        width: 20
        height: 20
        z: 5

        Rectangle {
            anchors.centerIn: parent
            width: 18
            height: 18
            radius: 9
            color: Qt.alpha(Kirigami.Theme.highlightColor, 0.35)
        }
        Rectangle {
            anchors.centerIn: parent
            width: 10
            height: 10
            radius: 5
            color: Kirigami.Theme.highlightColor
            border.color: "#ffffff"
            border.width: 2
        }
    }

    // Pan & Zoom mouse/touch interaction
    MouseArea {
        id: panArea
        anchors.fill: parent
        z: 4
        acceptedButtons: Qt.LeftButton
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor

        property real lastX: 0
        property real lastY: 0

        onPressed: (mouse) => {
            lastX = mouse.x
            lastY = mouse.y
        }

        onPositionChanged: (mouse) => {
            if (!pressed) {
                return
            }
            const dx = mouse.x - lastX
            const dy = mouse.y - lastY
            lastX = mouse.x
            lastY = mouse.y

            const centerPx = MapProjection.latLonToWorldPixel(root.centerLat, root.centerLon, root.zoomLevel)
            const nextLatLon = MapProjection.worldPixelToLatLon(centerPx.x - dx, centerPx.y - dy, root.zoomLevel)
            root.centerLat = nextLatLon.x
            root.centerLon = nextLatLon.y
        }

        onDoubleClicked: (mouse) => {
            root.zoomAroundPoint(1.0, mouse.x, mouse.y)
        }

        onWheel: (wheel) => {
            const step = wheel.angleDelta.y > 0 ? 0.65 : -0.65
            root.zoomAroundPoint(step, wheel.x, wheel.y)
            wheel.accepted = true
        }
    }

    // Floating zoom & recenter controls (top-right)
    ColumnLayout {
        visible: root.showZoomControls
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: root.topInset + (root.compactControls ? Kirigami.Units.smallSpacing : Kirigami.Units.largeSpacing)
        anchors.rightMargin: root.compactControls ? Kirigami.Units.smallSpacing : Kirigami.Units.largeSpacing
        spacing: 4
        z: 10

        QQC2.ToolButton {
            icon.name: "zoom-in"
            display: QQC2.AbstractButton.IconOnly
            onClicked: root.zoomAroundPoint(1.0, root.width * 0.5, root.height * 0.5)
            background: Rectangle {
                radius: 6
                color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.88)
                border.color: Qt.alpha(Kirigami.Theme.textColor, 0.18)
            }
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.text: "Zoom in"
        }

        QQC2.ToolButton {
            icon.name: "zoom-out"
            display: QQC2.AbstractButton.IconOnly
            onClicked: root.zoomAroundPoint(-1.0, root.width * 0.5, root.height * 0.5)
            background: Rectangle {
                radius: 6
                color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.88)
                border.color: Qt.alpha(Kirigami.Theme.textColor, 0.18)
            }
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.text: "Zoom out"
        }

        QQC2.ToolButton {
            icon.name: "find-location"
            display: QQC2.AbstractButton.IconOnly
            onClicked: root.recenterOnActiveCity()
            background: Rectangle {
                radius: 6
                color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.88)
                border.color: Qt.alpha(Kirigami.Theme.textColor, 0.18)
            }
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.text: "Center on active city"
        }
    }

    // Dynamic layer intensity legend + attribution pill (top-left)
    MapLegendCard {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: root.topInset + (root.compactControls ? Kirigami.Units.smallSpacing : Kirigami.Units.largeSpacing)
        anchors.leftMargin: root.compactControls ? Kirigami.Units.smallSpacing : Kirigami.Units.largeSpacing
        z: 10
        width: Math.min(
            Math.max(120, root.width - (root.showZoomControls ? (root.compactControls ? 54 : 76) : (Kirigami.Units.smallSpacing * 2))),
            implicitWidth)
        controller: root.controller
        layerId: root.effectiveLayerId
        compact: true
        footerText: {
            if (!root.controller) return ""
            const base = root.controller.basemapAttribution(root.isDarkUi)
            if (root.effectiveLayerId === "radar") {
                const r = root.controller.radarModel ? root.controller.radarModel.attribution : ""
                return r ? (r + " • " + base) : base
            }
            const _tick = root.overlayRefreshTick
            const _owm = root.controller.settings ? root.controller.settings.useOwmMapOverlays : false
            const ov = root.controller.overlayAttributionForLayer(root.effectiveLayerId)
            return ov ? (ov + " • " + base) : base
        }
    }

    // Rate-limit (HTTP 429) warning banner
    Kirigami.InlineMessage {
        visible: root.effectiveLayerId === "radar" && Boolean(root.controller && root.controller.radarModel && root.controller.radarModel.rateLimited)
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.margins: root.compactControls ? Kirigami.Units.smallSpacing : Kirigami.Units.largeSpacing
        width: Math.min(parent.width - 20, 520)
        z: 13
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

    // Error banner if radar provider fails or needs key
    Rectangle {
        visible: root.effectiveLayerId === "radar" && Boolean(root.controller && root.controller.radarModel && root.controller.radarModel.errorString !== ""
                 && !root.controller.radarModel.rateLimited)
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.margins: Kirigami.Units.largeSpacing
        z: 12
        radius: 6
        color: Qt.alpha(Kirigami.Theme.negativeBackgroundColor, 0.92)
        border.color: Kirigami.Theme.negativeTextColor
        implicitWidth: Math.min(parent.width - 24, errLbl.implicitWidth + 20)
        implicitHeight: errLbl.implicitHeight + 12

        QQC2.Label {
            id: errLbl
            anchors.centerIn: parent
            width: parent.width - 16
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            text: root.controller && root.controller.radarModel ? root.controller.radarModel.errorString : ""
            color: Kirigami.Theme.negativeTextColor
            font.pointSize: Kirigami.Theme.smallFont.pointSize
        }
    }
}
