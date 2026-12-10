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
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: root.topInset + (root.compactControls ? Kirigami.Units.smallSpacing : Kirigami.Units.largeSpacing)
        anchors.leftMargin: root.compactControls ? Kirigami.Units.smallSpacing : Kirigami.Units.largeSpacing
        z: 10
        radius: 6
        color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.85)
        border.color: Qt.alpha(Kirigami.Theme.textColor, 0.14)
        implicitWidth: Math.min(
            Math.max(120, root.width - (root.showZoomControls ? (root.compactControls ? 54 : 76) : (Kirigami.Units.smallSpacing * 2))),
            legendCol.implicitWidth + 14)
        implicitHeight: legendCol.implicitHeight + 10
        clip: true

        ColumnLayout {
            id: legendCol
            anchors.fill: parent
            anchors.margins: 5
            anchors.leftMargin: 7
            anchors.rightMargin: 7
            spacing: 3

            readonly property string activeLayer: root.effectiveLayerId
            readonly property string radarSource: root.controller && root.controller.radarModel
                ? root.controller.radarModel.activeSource : "rainviewer"
            readonly property bool imperial: root.controller && root.controller.settings
                ? root.controller.settings.isImperial : false
            readonly property bool inEumetsatDisk: root.controller && root.controller.activeLocation
                ? (root.controller.activeLocation.latitude >= -55.0 && root.controller.activeLocation.latitude <= 72.0
                   && root.controller.activeLocation.longitude >= -55.0 && root.controller.activeLocation.longitude <= 55.0)
                : false
            readonly property int barWidth: root.compactControls ? 82 : 120

            RowLayout {
                spacing: 6

                QQC2.Label {
                    visible: legendCol.activeLayer !== "storms"
                             && legendCol.activeLayer !== "us_alerts"
                             && !(legendCol.activeLayer === "dust" && legendCol.inEumetsatDisk)
                    text: {
                        switch (legendCol.activeLayer) {
                        case "satellite": return "Warm"
                        case "clouds": return "0%"
                        case "humidity": return "0%"
                        case "temp": return legendCol.imperial ? "-40°F" : "-40°"
                        case "pressure": return "940"
                        case "precip": return "0"
                        case "snow": return "0.1"
                        case "uv": return "0"
                        case "aqi": return "Good"
                        case "wind": return "Calm"
                        case "gusts": return legendCol.imperial ? "17" : "28"
                        case "lightning":
                        case "fires":
                        case "pollen":
                        case "dust": return "Low"
                        default:
                            return legendCol.radarSource === "eumetsat_rain" ? "0" : "Light"
                        }
                    }
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                    opacity: 0.8
                }

                // EUMETSAT MTG H40B (Europe/Africa)
                Rectangle {
                    visible: legendCol.activeLayer === "radar" && legendCol.radarSource === "eumetsat_rain"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#ccffcc" }
                        GradientStop { position: 0.14; color: "#66cc66" }
                        GradientStop { position: 0.22; color: "#33b233" }
                        GradientStop { position: 0.33; color: "#3399cc" }
                        GradientStop { position: 0.48; color: "#0000ff" }
                        GradientStop { position: 0.65; color: "#6600cc" }
                        GradientStop { position: 0.82; color: "#9933cc" }
                        GradientStop { position: 0.94; color: "#cc0099" }
                        GradientStop { position: 1.00; color: "#7f007f" }
                    }
                }
                // DWD Niederschlagsradar
                Rectangle {
                    visible: legendCol.activeLayer === "radar" && legendCol.radarSource === "dwd_eu"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#33ffff" }
                        GradientStop { position: 0.16; color: "#019934" }
                        GradientStop { position: 0.36; color: "#ffff01" }
                        GradientStop { position: 0.57; color: "#ff8901" }
                        GradientStop { position: 0.75; color: "#fe0000" }
                        GradientStop { position: 0.90; color: "#cc0098" }
                        GradientStop { position: 1.00; color: "#0000fe" }
                    }
                }
                // MSC GeoMet Canada
                Rectangle {
                    visible: legendCol.activeLayer === "radar" && legendCol.radarSource === "geomet_ca"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#92c9fe" }
                        GradientStop { position: 0.20; color: "#00e737" }
                        GradientStop { position: 0.35; color: "#009800" }
                        GradientStop { position: 0.50; color: "#f3f800" }
                        GradientStop { position: 0.68; color: "#fe4000" }
                        GradientStop { position: 0.84; color: "#f6069d" }
                        GradientStop { position: 1.00; color: "#300049" }
                    }
                }
                // IEM / NOAA NEXRAD
                Rectangle {
                    visible: legendCol.activeLayer === "radar" && legendCol.radarSource === "nexrad"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#04e9e7" }
                        GradientStop { position: 0.25; color: "#00ff00" }
                        GradientStop { position: 0.48; color: "#009000" }
                        GradientStop { position: 0.66; color: "#ffff00" }
                        GradientStop { position: 0.82; color: "#ff0000" }
                        GradientStop { position: 1.00; color: "#ff00ff" }
                    }
                }
                // RainViewer Universal Blue / fallback
                Rectangle {
                    visible: legendCol.activeLayer === "radar"
                             && legendCol.radarSource !== "eumetsat_rain"
                             && legendCol.radarSource !== "dwd_eu"
                             && legendCol.radarSource !== "geomet_ca"
                             && legendCol.radarSource !== "nexrad"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#88ddee" }
                        GradientStop { position: 0.28; color: "#0099ff" }
                        GradientStop { position: 0.50; color: "#0055cc" }
                        GradientStop { position: 0.68; color: "#ffee00" }
                        GradientStop { position: 0.84; color: "#ff8800" }
                        GradientStop { position: 0.94; color: "#dd0000" }
                        GradientStop { position: 1.00; color: "#cc00aa" }
                    }
                }
                // IR Satellite
                Rectangle {
                    visible: legendCol.activeLayer === "satellite"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    border.color: Qt.alpha(Kirigami.Theme.textColor, 0.2)
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "#1e293b" }
                        GradientStop { position: 0.5; color: "#94a3b8" }
                        GradientStop { position: 1.0; color: "#ffffff" }
                    }
                }
                // GDPS Total Cloud Cover
                Rectangle {
                    visible: legendCol.activeLayer === "clouds"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    border.color: Qt.alpha(Kirigami.Theme.textColor, 0.2)
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#202020" }
                        GradientStop { position: 0.50; color: "#868686" }
                        GradientStop { position: 1.00; color: "#f5f5f5" }
                    }
                }
                // GDPS Temperature
                Rectangle {
                    visible: legendCol.activeLayer === "temp"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#00008a" }
                        GradientStop { position: 0.25; color: "#0081fd" }
                        GradientStop { position: 0.50; color: "#bafd43" }
                        GradientStop { position: 0.75; color: "#f92500" }
                        GradientStop { position: 1.00; color: "#6d0000" }
                    }
                }
                // GDPS Pressure & Isobars
                Rectangle {
                    visible: legendCol.activeLayer === "pressure"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#000086" }
                        GradientStop { position: 0.25; color: "#0043ef" }
                        GradientStop { position: 0.50; color: "#7ffd7f" }
                        GradientStop { position: 0.75; color: "#f14800" }
                        GradientStop { position: 1.00; color: "#950000" }
                    }
                }
                // GDPS Precipitation Forecast
                Rectangle {
                    visible: legendCol.activeLayer === "precip"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#00007f" }
                        GradientStop { position: 0.28; color: "#007efd" }
                        GradientStop { position: 0.56; color: "#98fd65" }
                        GradientStop { position: 0.82; color: "#fd6500" }
                        GradientStop { position: 1.00; color: "#7f0000" }
                    }
                }
                // GDPS Snowfall
                Rectangle {
                    visible: legendCol.activeLayer === "snow"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#00009e" }
                        GradientStop { position: 0.25; color: "#0082fd" }
                        GradientStop { position: 0.50; color: "#a3fd5a" }
                        GradientStop { position: 0.75; color: "#fd4f00" }
                        GradientStop { position: 1.00; color: "#9e0000" }
                    }
                }
                // GDPS Relative Humidity
                Rectangle {
                    visible: legendCol.activeLayer === "humidity"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#8c510a" }
                        GradientStop { position: 0.35; color: "#f6e8c3" }
                        GradientStop { position: 0.65; color: "#80cdc1" }
                        GradientStop { position: 1.00; color: "#003c30" }
                    }
                }
                // GDPS Wind Gusts
                Rectangle {
                    visible: legendCol.activeLayer === "gusts"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#cbe4fe" }
                        GradientStop { position: 0.34; color: "#fefdcb" }
                        GradientStop { position: 0.66; color: "#fe9833" }
                        GradientStop { position: 0.85; color: "#ff0000" }
                        GradientStop { position: 1.00; color: "#b300b3" }
                    }
                }
                // Wind Streamlines
                Rectangle {
                    visible: legendCol.activeLayer === "wind"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "#7dd3fc" }
                        GradientStop { position: 0.25; color: "#4ade80" }
                        GradientStop { position: 0.50; color: "#facc15" }
                        GradientStop { position: 0.75; color: "#fb923c" }
                        GradientStop { position: 1.0; color: "#f472b6" }
                    }
                }
                // UV Index
                Rectangle {
                    visible: legendCol.activeLayer === "uv"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "#22c55e" }
                        GradientStop { position: 0.35; color: "#facc15" }
                        GradientStop { position: 0.65; color: "#f97316" }
                        GradientStop { position: 0.85; color: "#ef4444" }
                        GradientStop { position: 1.0; color: "#a855f7" }
                    }
                }
                // Lightning & Wildfires
                Rectangle {
                    visible: legendCol.activeLayer === "lightning" || legendCol.activeLayer === "fires"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#ffffc9" }
                        GradientStop { position: 0.50; color: "#fd8e3c" }
                        GradientStop { position: 1.00; color: "#8b0026" }
                    }
                }
                // Air Quality (US EPA AQI)
                Rectangle {
                    visible: legendCol.activeLayer === "aqi"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#009966" }
                        GradientStop { position: 0.25; color: "#ffde33" }
                        GradientStop { position: 0.50; color: "#ff9933" }
                        GradientStop { position: 0.75; color: "#cc0033" }
                        GradientStop { position: 1.00; color: "#660099" }
                    }
                }
                // Dust Plumes (MTG RGB chips in Europe/Africa, MODIS AOD elsewhere)
                RowLayout {
                    visible: legendCol.activeLayer === "dust" && legendCol.inEumetsatDisk
                    spacing: 3
                    Rectangle { Layout.preferredWidth: 16; Layout.preferredHeight: 6; radius: 2; color: "#e8389b" }
                    Rectangle { Layout.preferredWidth: 16; Layout.preferredHeight: 6; radius: 2; color: "#d68a5c" }
                    Rectangle { Layout.preferredWidth: 16; Layout.preferredHeight: 6; radius: 2; color: "#3b82f6" }
                    Rectangle { Layout.preferredWidth: 16; Layout.preferredHeight: 6; radius: 2; color: "#8b0000" }
                    QQC2.Label {
                        text: "Dust RGB"
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.8
                    }
                }
                Rectangle {
                    visible: legendCol.activeLayer === "dust" && !legendCol.inEumetsatDisk
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#f5e1a4" }
                        GradientStop { position: 0.50; color: "#e87d2e" }
                        GradientStop { position: 1.00; color: "#7f1d1d" }
                    }
                }
                // Pollen
                Rectangle {
                    visible: legendCol.activeLayer === "pollen"
                    Layout.preferredWidth: legendCol.barWidth
                    Layout.preferredHeight: 6
                    radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: "#86efac" }
                        GradientStop { position: 0.50; color: "#facc15" }
                        GradientStop { position: 1.00; color: "#ef4444" }
                    }
                }
                // Storm Cells (RDT)
                RowLayout {
                    visible: legendCol.activeLayer === "storms"
                    spacing: 5
                    Rectangle {
                        Layout.preferredWidth: 18
                        Layout.preferredHeight: 8
                        radius: 2
                        color: "transparent"
                        border.color: "#ff0000"
                        border.width: 2
                    }
                    QQC2.Label {
                        text: "Storm Cells"
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.85
                    }
                }
                // NOAA NWS Alerts
                RowLayout {
                    visible: legendCol.activeLayer === "us_alerts"
                    spacing: 3
                    Rectangle { Layout.preferredWidth: 14; Layout.preferredHeight: 6; radius: 2; color: "#38bdf8" }
                    Rectangle { Layout.preferredWidth: 14; Layout.preferredHeight: 6; radius: 2; color: "#facc15" }
                    Rectangle { Layout.preferredWidth: 14; Layout.preferredHeight: 6; radius: 2; color: "#ef4444" }
                    Rectangle { Layout.preferredWidth: 14; Layout.preferredHeight: 6; radius: 2; color: "#d946ef" }
                    QQC2.Label {
                        text: "NWS Alerts"
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.85
                    }
                }

                QQC2.Label {
                    visible: legendCol.activeLayer !== "storms"
                             && legendCol.activeLayer !== "us_alerts"
                             && !(legendCol.activeLayer === "dust" && legendCol.inEumetsatDisk)
                    text: {
                        switch (legendCol.activeLayer) {
                        case "satellite": return "Cold"
                        case "clouds":
                        case "humidity": return "100%"
                        case "temp": return legendCol.imperial ? "104°F" : "+40°"
                        case "pressure": return "1080"
                        case "precip": return legendCol.imperial ? "2 in/h" : "50+"
                        case "snow": return legendCol.imperial ? "39 in" : "100+"
                        case "uv": return "11+"
                        case "aqi": return "Haz"
                        case "wind": return "Storm"
                        case "gusts": return legendCol.imperial ? "73+ mph" : "117+"
                        case "lightning":
                        case "fires":
                        case "pollen":
                        case "dust": return "High"
                        default:
                            return legendCol.radarSource === "eumetsat_rain"
                                ? (legendCol.imperial ? "2.0+ in/h" : "50+ mm/h")
                                : "Heavy"
                        }
                    }
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                    opacity: 0.8
                }
            }

            QQC2.Label {
                Layout.fillWidth: true
                text: {
                    if (!root.controller) return ""
                    const base = root.controller.basemapAttribution(root.isDarkUi)
                    if (legendCol.activeLayer === "radar") {
                        const r = root.controller.radarModel ? root.controller.radarModel.attribution : ""
                        return r ? (r + " • " + base) : base
                    }
                    const _tick = root.overlayRefreshTick
                    const _owm = root.controller.settings ? root.controller.settings.useOwmMapOverlays : false
                    const ov = root.controller.overlayAttributionForLayer(legendCol.activeLayer)
                    return ov ? (ov + " • " + base) : base
                }
                font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                opacity: 0.65
                elide: Text.ElideRight
            }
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
