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
    property real topInset: 0

    readonly property bool isDarkUi: Kirigami.Theme.backgroundColor.hslLightness < 0.5
    readonly property string basemapTpl: controller ? controller.basemapUrlTemplate(isDarkUi) : ""
    readonly property string basemapOverlayTpl: controller ? controller.basemapOverlayUrlTemplate(isDarkUi) : ""
    readonly property string radarTpl: controller && controller.radarModel ? controller.radarModel.currentTileUrlTemplate : ""
    readonly property int radarMaxZoom: controller && controller.radarModel ? controller.radarModel.currentMaxNativeZoom : 7
    readonly property double radarOpacity: controller && controller.radarModel ? controller.radarModel.opacity : 0.72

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
            model: root.tiles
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

    // Radar intensity legend + attribution pill (top-left)
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: root.topInset + (root.compactControls ? Kirigami.Units.smallSpacing : Kirigami.Units.largeSpacing)
        anchors.leftMargin: root.compactControls ? Kirigami.Units.smallSpacing : Kirigami.Units.largeSpacing
        z: 10
        radius: 6
        color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.85)
        border.color: Qt.alpha(Kirigami.Theme.textColor, 0.14)
        implicitWidth: Math.min(Math.max(120, root.width - (root.compactControls ? 54 : 76)), legendCol.implicitWidth + 14)
        implicitHeight: legendCol.implicitHeight + 10
        clip: true

        ColumnLayout {
            id: legendCol
            anchors.fill: parent
            anchors.margins: 5
            anchors.leftMargin: 7
            anchors.rightMargin: 7
            spacing: 3

            readonly property string radarSource: root.controller && root.controller.radarModel
                ? root.controller.radarModel.activeSource : "rainviewer"
            readonly property bool imperial: root.controller && root.controller.settings
                ? root.controller.settings.isImperial : false

            RowLayout {
                spacing: 6
                QQC2.Label {
                    text: legendCol.radarSource === "eumetsat_rain" ? "0" : "Light"
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                    opacity: 0.8
                }
                // EUMETSAT MTG H40B (Europe/Africa)
                Rectangle {
                    visible: legendCol.radarSource === "eumetsat_rain"
                    Layout.preferredWidth: root.compactControls ? 82 : 120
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
                    visible: legendCol.radarSource === "dwd_eu"
                    Layout.preferredWidth: root.compactControls ? 82 : 120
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
                    visible: legendCol.radarSource === "geomet_ca"
                    Layout.preferredWidth: root.compactControls ? 82 : 120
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
                    visible: legendCol.radarSource === "nexrad"
                    Layout.preferredWidth: root.compactControls ? 82 : 120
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
                    visible: legendCol.radarSource !== "eumetsat_rain"
                             && legendCol.radarSource !== "dwd_eu"
                             && legendCol.radarSource !== "geomet_ca"
                             && legendCol.radarSource !== "nexrad"
                    Layout.preferredWidth: root.compactControls ? 82 : 120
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
                QQC2.Label {
                    text: legendCol.radarSource === "eumetsat_rain"
                        ? (legendCol.imperial ? "2.0+ in/h" : "50+ mm/h")
                        : "Heavy"
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                    opacity: 0.8
                }
            }

            QQC2.Label {
                Layout.fillWidth: true
                text: (root.controller && root.controller.radarModel ? root.controller.radarModel.attribution : "")
                      + " • " + (root.controller ? root.controller.basemapAttribution(root.isDarkUi) : "")
                font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                opacity: 0.65
                elide: Text.ElideRight
            }
        }
    }

    // Rate-limit (HTTP 429) warning banner
    Kirigami.InlineMessage {
        visible: root.controller && root.controller.radarModel && root.controller.radarModel.rateLimited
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
        visible: root.controller && root.controller.radarModel && root.controller.radarModel.errorString !== ""
                 && !root.controller.radarModel.rateLimited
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
