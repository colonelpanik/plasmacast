import QtQuick
import QtWebEngine
import QtWebChannel
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

Item {
    id: root

    required property WeatherController controller
    property string layerMode: "radar"
    property string layerKind: "radar" // "radar" | "overlay" | "weatherGrid" | "aqGrid"
    property int forecastFrameIndex: 0
    property double overlayOpacity: 0.78
    property string overlayTileUrlTemplate: ""
    property var overlayExtraTileUrlTemplates: []
    property int overlayMaxNativeZoom: 11
    property string overlayAttribution: ""
    property var animationFrames: []
    property bool animationPlaying: false

    property int framesLoadedCount: 0
    property int framesTotalCount: 0
    property int framesRemainingCount: 0

    readonly property bool isDarkUi: Kirigami.Theme.backgroundColor.hslLightness < 0.5

    function zoomIn() { mapBridge.zoomStepRequested(1.0) }
    function zoomOut() { mapBridge.zoomStepRequested(-1.0) }
    function recenter() { mapBridge.recenterRequested() }
    function refreshGrid() { mapBridge.gridRefreshRequested() }
    function clearInspectPin() { mapBridge.clearInspectPinRequested() }

    function currentTileTpl() {
        if (root.layerKind === "overlay") {
            return root.overlayTileUrlTemplate
        }
        return root.controller && root.controller.radarModel ? root.controller.radarModel.currentTileUrlTemplate : ""
    }

    function currentExtraTileTpls() {
        if (root.layerKind === "overlay" && root.overlayExtraTileUrlTemplates) {
            return root.overlayExtraTileUrlTemplates
        }
        return []
    }

    function currentTileMaxZoom() {
        if (root.layerKind === "overlay") {
            return root.overlayMaxNativeZoom
        }
        return root.controller && root.controller.radarModel ? root.controller.radarModel.currentMaxNativeZoom : 7
    }

    function currentTileOpacity() {
        if (root.layerKind === "overlay") {
            return root.overlayOpacity
        }
        return root.controller && root.controller.radarModel ? root.controller.radarModel.opacity : 0.72
    }

    function currentTileAttribution() {
        if (root.layerKind === "overlay") {
            return root.overlayAttribution
        }
        return root.controller && root.controller.radarModel ? root.controller.radarModel.attribution : ""
    }

    function currentForecastKind() {
        if (root.layerKind === "radar" && root.controller && root.controller.radarModel) {
            return root.controller.radarModel.currentForecastKind
        }
        return ""
    }

    function currentForecastOffsetMinutes() {
        if (root.layerKind === "radar" && root.controller && root.controller.radarModel) {
            return root.controller.radarModel.currentForecastOffsetMinutes
        }
        return 0
    }

    QtObject {
        id: mapBridge
        WebChannel.id: "mapBridge"

        property bool isDarkUi: root.isDarkUi
        property string basemapUrlTemplate: root.controller ? root.controller.basemapUrlTemplate(root.isDarkUi) : ""
        property string basemapOverlayUrlTemplate: root.controller ? root.controller.basemapOverlayUrlTemplate(root.isDarkUi) : ""
        property string basemapAttribution: root.controller ? root.controller.basemapAttribution(root.isDarkUi) : ""
        property string layerMode: root.layerMode
        property string layerKind: root.layerKind
        property string radarTileUrlTemplate: root.currentTileTpl()
        property var radarExtraTileUrlTemplates: root.currentExtraTileTpls()
        property int radarMaxNativeZoom: root.currentTileMaxZoom()
        property double radarOpacity: root.currentTileOpacity()
        property string radarAttribution: root.currentTileAttribution()
        property string radarForecastKind: root.currentForecastKind()
        property int radarForecastOffsetMinutes: root.currentForecastOffsetMinutes()
        property double overlayOpacity: root.overlayOpacity
        property double initialZoom: root.controller && root.controller.settings ? root.controller.settings.lastMapZoom : 6.0
        property int forecastFrameIndex: root.forecastFrameIndex
        property bool mapVisible: root.visible
        property var animationFrames: root.animationFrames
        property bool animationPlaying: root.animationPlaying
        property double cityLat: root.controller && root.controller.activeLocation ? root.controller.activeLocation.latitude : 40.71427
        property double cityLon: root.controller && root.controller.activeLocation ? root.controller.activeLocation.longitude : -74.00597
        property string cityName: root.controller && root.controller.activeLocation ? root.controller.activeLocation.name : ""
        property var savedCityPins: root.controller ? root.controller.savedCityPins : []

        signal cityChanged(double lat, double lon, string name)
        signal savedCitiesUpdated(var pins)
        signal visualConfigChanged(var config)
        signal radarFrameChanged(string tpl, var extraTpls, int maxZoom, double opacity, string attr, string forecastKind, int forecastOffsetMinutes)
        signal forecastFrameChanged(int idx)
        signal gridPayloadReceived(var grid)
        signal aqGridPayloadReceived(var grid)
        signal zoomStepRequested(double delta)
        signal recenterRequested()
        signal gridRefreshRequested()
        signal clearInspectPinRequested()

        function requestGrid(north, south, east, west) {
            if (root.controller) {
                root.controller.fetchGridForViewport(north, south, east, west)
            }
        }

        function requestAirQualityGrid(north, south, east, west) {
            if (root.controller) {
                root.controller.fetchAirQualityGridForViewport(north, south, east, west)
            }
        }

        function reportRadarRateLimit(retrySeconds) {
            if (root.layerKind === "radar" && root.controller && root.controller.radarModel) {
                root.controller.radarModel.notifyRateLimited(retrySeconds)
            }
        }

        function reportFrameDownloadProgress(loaded, total) {
            const safeTotal = Math.max(0, total)
            const safeLoaded = Math.max(0, Math.min(safeTotal, loaded))
            root.framesTotalCount = safeTotal
            root.framesLoadedCount = safeLoaded
            root.framesRemainingCount = Math.max(0, safeTotal - safeLoaded)
        }

        function reportZoomChanged(zoomLevel) {
            if (root.controller && root.controller.settings) {
                root.controller.settings.lastMapZoom = zoomLevel
            }
        }

        function reportMapClicked(lat, lon) {
            if (root.controller) {
                root.controller.inspectMapPoint(lat, lon)
            }
        }

        function reportSavedCityClicked(index) {
            if (root.controller) {
                root.controller.selectLocation(index)
            }
        }
    }

    function pushVisualConfig() {
        mapBridge.visualConfigChanged({
            isDarkUi: root.isDarkUi,
            basemapUrlTemplate: root.controller ? root.controller.basemapUrlTemplate(root.isDarkUi) : "",
            basemapOverlayUrlTemplate: root.controller ? root.controller.basemapOverlayUrlTemplate(root.isDarkUi) : "",
            basemapAttribution: root.controller ? root.controller.basemapAttribution(root.isDarkUi) : "",
            layerMode: root.layerMode,
            layerKind: root.layerKind,
            radarTileUrlTemplate: root.currentTileTpl(),
            radarExtraTileUrlTemplates: root.currentExtraTileTpls(),
            radarMaxNativeZoom: root.currentTileMaxZoom(),
            radarOpacity: root.currentTileOpacity(),
            radarAttribution: root.currentTileAttribution(),
            radarForecastKind: root.currentForecastKind(),
            radarForecastOffsetMinutes: root.currentForecastOffsetMinutes(),
            overlayOpacity: root.overlayOpacity,
            forecastFrameIndex: root.forecastFrameIndex,
            mapVisible: root.visible,
            animationFrames: root.animationFrames || [],
            animationPlaying: root.animationPlaying
        })
    }

    onVisibleChanged: pushVisualConfig()
    onLayerModeChanged: pushVisualConfig()
    onLayerKindChanged: pushVisualConfig()
    onIsDarkUiChanged: pushVisualConfig()
    onOverlayOpacityChanged: pushVisualConfig()
    onAnimationFramesChanged: pushVisualConfig()
    onAnimationPlayingChanged: pushVisualConfig()
    onOverlayTileUrlTemplateChanged: {
        if (root.layerKind === "overlay") {
            mapBridge.radarFrameChanged(root.overlayTileUrlTemplate,
                                        root.overlayExtraTileUrlTemplates || [],
                                        root.overlayMaxNativeZoom,
                                        root.overlayOpacity,
                                        root.overlayAttribution,
                                        "",
                                        0)
        }
    }
    onOverlayExtraTileUrlTemplatesChanged: {
        if (root.layerKind === "overlay") {
            mapBridge.radarFrameChanged(root.overlayTileUrlTemplate,
                                        root.overlayExtraTileUrlTemplates || [],
                                        root.overlayMaxNativeZoom,
                                        root.overlayOpacity,
                                        root.overlayAttribution,
                                        "",
                                        0)
        }
    }
    onForecastFrameIndexChanged: mapBridge.forecastFrameChanged(forecastFrameIndex)

    Connections {
        target: root.controller
        function onActiveLocationChanged() {
            if (root.controller && root.controller.activeLocation) {
                mapBridge.cityChanged(root.controller.activeLocation.latitude,
                                      root.controller.activeLocation.longitude,
                                      root.controller.activeLocation.name)
            }
        }
        function onGridDataReady(gridData) {
            mapBridge.gridPayloadReceived(gridData)
        }
        function onAirQualityGridReady(gridData) {
            mapBridge.aqGridPayloadReceived(gridData)
        }
        function onSavedCityPinsChanged() {
            if (root.controller) {
                mapBridge.savedCitiesUpdated(root.controller.savedCityPins)
            }
        }
    }

    Connections {
        target: root.controller ? root.controller.settings : null
        function onSettingsChanged() {
            root.pushVisualConfig()
        }
    }

    Connections {
        target: root.controller ? root.controller.radarModel : null
        function onCurrentFrameChanged() {
            if (root.layerKind === "radar") {
                mapBridge.radarFrameChanged(root.currentTileTpl(),
                                            [],
                                            root.currentTileMaxZoom(),
                                            root.currentTileOpacity(),
                                            root.currentTileAttribution(),
                                            root.currentForecastKind(),
                                            root.currentForecastOffsetMinutes())
            }
        }
        function onOpacityChanged() {
            if (root.layerKind === "radar") {
                mapBridge.radarFrameChanged(root.currentTileTpl(),
                                            [],
                                            root.currentTileMaxZoom(),
                                            root.currentTileOpacity(),
                                            root.currentTileAttribution(),
                                            root.currentForecastKind(),
                                            root.currentForecastOffsetMinutes())
            }
        }
        function onSourceChanged() {
            if (root.layerKind === "radar") {
                mapBridge.radarFrameChanged(root.currentTileTpl(),
                                            [],
                                            root.currentTileMaxZoom(),
                                            root.currentTileOpacity(),
                                            root.currentTileAttribution(),
                                            root.currentForecastKind(),
                                            root.currentForecastOffsetMinutes())
            }
        }
    }

    WebChannel {
        id: channel
        registeredObjects: [mapBridge]
    }

    WebEngineView {
        id: webView
        anchors.fill: parent
        webChannel: channel
        backgroundColor: root.isDarkUi ? "#12161f" : "#dde5ee"
        url: "qrc:/plasmacast/map/moving_map.html"
        settings.localContentCanAccessRemoteUrls: true
        settings.accelerated2dCanvasEnabled: true
        settings.webGLEnabled: true
    }
}
