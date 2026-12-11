import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

Kirigami.ScrollablePage {
    id: root

    required property WeatherController controller
    signal openMapsRequested()
    signal openMapsLayerRequested(string layerId)
    signal openCitiesRequested()

    property int expandedDayIndex: -1
    property bool alertsExpanded: false
    property bool aqiDetailsExpanded: false
    property bool astronomyExpanded: false

    title: controller.activeLocation && controller.activeLocation.name !== ""
        ? controller.activeLocation.displayName
        : "Weather Dashboard"

    actions: [
        Kirigami.Action {
            text: "Moving Maps"
            icon.name: "globe"
            onTriggered: root.openMapsRequested()
        },
        Kirigami.Action {
            text: "Search Cities"
            icon.name: "search"
            onTriggered: root.openCitiesRequested()
        },
        Kirigami.Action {
            text: "Refresh"
            icon.name: "view-refresh"
            enabled: !controller.loading
            onTriggered: controller.refreshWeather()
        }
    ]

    ColumnLayout {
        width: parent.width
        spacing: Kirigami.Units.largeSpacing

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: controller.errorString !== ""
            type: Kirigami.MessageType.Warning
            text: controller.errorString
        }

        // Severe Weather Alerts Collapsible Banner (NOAA NWS / Meteoalarm)
        Rectangle {
            id: alertsBanner
            Layout.fillWidth: true
            visible: controller.alertCount > 0
            radius: 12
            readonly property var primaryAlert: controller.activeAlerts.length > 0 ? controller.activeAlerts[0] : ({})
            readonly property bool isHighSeverity: {
                const sev = primaryAlert && primaryAlert.severity ? String(primaryAlert.severity) : ""
                return sev === "Extreme" || sev === "Severe"
            }
            color: isHighSeverity ? Qt.alpha("#ef4444", 0.16) : Qt.alpha("#f59e0b", 0.16)
            border.color: isHighSeverity ? Qt.alpha("#ef4444", 0.55) : Qt.alpha("#f59e0b", 0.55)
            border.width: 1.5
            implicitHeight: alertsCol.implicitHeight + 18

            ColumnLayout {
                id: alertsCol
                anchors.fill: parent
                anchors.margins: 10
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Kirigami.Icon {
                        source: "dialog-warning"
                        color: alertsBanner.isHighSeverity ? "#ef4444" : "#f59e0b"
                        implicitWidth: 22
                        implicitHeight: 22
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        QQC2.Label {
                            text: {
                                const ev = alertsBanner.primaryAlert.event || "Weather Advisory"
                                return controller.alertCount > 1
                                    ? (ev + "  (+" + (controller.alertCount - 1) + " more)")
                                    : ev
                            }
                            font.bold: true
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        QQC2.Label {
                            text: {
                                const parts = []
                                if (alertsBanner.primaryAlert.area) parts.push(alertsBanner.primaryAlert.area)
                                if (alertsBanner.primaryAlert.expiresLabel) parts.push("Until " + alertsBanner.primaryAlert.expiresLabel)
                                if (alertsBanner.primaryAlert.source) parts.push(alertsBanner.primaryAlert.source)
                                return parts.join("  •  ")
                            }
                            font.pointSize: Kirigami.Theme.smallFont.pointSize
                            opacity: 0.8
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    QQC2.ToolButton {
                        text: root.alertsExpanded ? "Hide Details" : "Details"
                        icon.name: root.alertsExpanded ? "arrow-up" : "arrow-down"
                        onClicked: root.alertsExpanded = !root.alertsExpanded
                    }
                }

                ColumnLayout {
                    visible: root.alertsExpanded
                    Layout.fillWidth: true
                    spacing: 8

                    Repeater {
                        model: controller.activeAlerts
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            radius: 8
                            color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.55)
                            border.color: Qt.alpha(Kirigami.Theme.textColor, 0.12)
                            implicitHeight: alertItemCol.implicitHeight + 14

                            ColumnLayout {
                                id: alertItemCol
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 3

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    QQC2.Label {
                                        text: modelData.headline || modelData.event || "Weather Alert"
                                        font.bold: true
                                        wrapMode: Text.WordWrap
                                        Layout.fillWidth: true
                                    }
                                    Rectangle {
                                        radius: 4
                                        color: (modelData.severity === "Extreme" || modelData.severity === "Severe")
                                            ? Qt.alpha("#ef4444", 0.22) : Qt.alpha("#f59e0b", 0.22)
                                        implicitWidth: sevLbl.implicitWidth + 10
                                        implicitHeight: sevLbl.implicitHeight + 4
                                        QQC2.Label {
                                            id: sevLbl
                                            anchors.centerIn: parent
                                            text: modelData.severity || "Advisory"
                                            font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                                            font.bold: true
                                        }
                                    }
                                }

                                QQC2.Label {
                                    visible: Boolean(modelData.area || modelData.expiresLabel)
                                    text: (modelData.area ? modelData.area : "")
                                        + (modelData.expiresLabel ? ("  •  Expires " + modelData.expiresLabel) : "")
                                        + (modelData.source ? ("  •  " + modelData.source) : "")
                                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                                    opacity: 0.72
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }

                                QQC2.Label {
                                    visible: Boolean(modelData.description && modelData.description.length > 0)
                                    text: modelData.description || ""
                                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                                    wrapMode: Text.WordWrap
                                    opacity: 0.88
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }
                }
            }
        }

        // Hero Current Conditions Card
        Rectangle {
            Layout.fillWidth: true
            radius: 14
            implicitHeight: heroLayout.implicitHeight + Kirigami.Units.largeSpacing * 3
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: Qt.alpha(Kirigami.Theme.highlightColor, 0.24) }
                GradientStop { position: 1.0; color: Qt.alpha(Kirigami.Theme.alternateBackgroundColor, 0.85) }
            }
            border.color: Qt.alpha(Kirigami.Theme.highlightColor, 0.32)

            RowLayout {
                id: heroLayout
                anchors.fill: parent
                anchors.margins: Kirigami.Units.largeSpacing * 1.5
                spacing: Kirigami.Units.largeSpacing * 2

                Kirigami.Icon {
                    source: controller.currentWeather.valid
                        ? controller.currentWeather.iconName
                        : "weather-few-clouds"
                    Layout.preferredWidth: 88
                    Layout.preferredHeight: 88
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        QQC2.Label {
                            text: controller.currentWeather.valid
                                ? controller.formatTemp(controller.currentWeather.temperatureC)
                                : "--°"
                            font.pointSize: Math.round(Kirigami.Theme.defaultFont.pointSize * 3.1)
                            font.bold: true
                        }
                        ColumnLayout {
                            spacing: 2
                            QQC2.Label {
                                text: controller.currentWeather.valid
                                    ? controller.currentWeather.conditionText
                                    : (controller.loading ? "Fetching weather..." : "Select a city")
                                font.pointSize: Math.round(Kirigami.Theme.defaultFont.pointSize * 1.35)
                                font.bold: true
                            }
                            QQC2.Label {
                                visible: controller.currentWeather.valid
                                text: "Feels like " + controller.formatTemp(controller.currentWeather.feelsLikeC)
                                    + "  •  High " + controller.formatTemp(controller.todayHighC)
                                    + "  •  Low " + controller.formatTemp(controller.todayLowC)
                                opacity: 0.8
                            }
                        }
                    }

                    // Imminent precipitation pill + 15-min hyperlocal nowcast intensity strip
                    Rectangle {
                        visible: controller.nextPrecipSummary !== ""
                        radius: 6
                        color: Qt.alpha("#38bdf8", 0.2)
                        border.color: Qt.alpha("#38bdf8", 0.45)
                        implicitWidth: precipPillCol.implicitWidth + 16
                        implicitHeight: precipPillCol.implicitHeight + 8

                        ColumnLayout {
                            id: precipPillCol
                            anchors.centerIn: parent
                            spacing: 4

                            RowLayout {
                                spacing: 5
                                Kirigami.Icon {
                                    source: "weather-showers-scattered"
                                    implicitWidth: 14
                                    implicitHeight: 14
                                }
                                QQC2.Label {
                                    text: controller.nextPrecipSummary
                                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                                    font.bold: true
                                }
                            }

                            // 15-minute bar strip when hyperlocal precipitation is detected
                            RowLayout {
                                visible: controller.hasMinutely15Precip && controller.minutely15Precip.length > 0
                                spacing: 3
                                Repeater {
                                    model: controller.minutely15Precip
                                    delegate: Item {
                                        required property var modelData
                                        Layout.preferredWidth: 14
                                        Layout.preferredHeight: 18
                                        Rectangle {
                                            anchors.bottom: parent.bottom
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            width: 10
                                            height: {
                                                const v = Math.max(modelData.precipMm || 0, (modelData.snowfallCm || 0) * 1.5)
                                                return v <= 0.02 ? 2 : Math.max(4, Math.min(18, Math.round(v * 9)))
                                            }
                                            radius: 2
                                            color: modelData.isSnow ? "#e0f2fe" : "#38bdf8"
                                            opacity: ((modelData.precipMm || 0) > 0.02 || (modelData.snowfallCm || 0) > 0.02) ? 0.95 : 0.25
                                        }
                                    }
                                }
                                QQC2.Label {
                                    text: "next 3h"
                                    font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                                    opacity: 0.72
                                    Layout.leftMargin: 4
                                }
                            }
                        }
                    }

                    QQC2.Label {
                        text: "Source: " + (controller.currentWeather.providerName || "Open-Meteo")
                            + "  •  " + (controller.showingCachedData
                                ? (controller.loading ? ("Cached " + controller.lastUpdatedLabel + " (updating...)") : ("Cached " + controller.lastUpdatedLabel))
                                : ("Last updated " + controller.lastUpdatedLabel))
                            + "  •  Auto-refresh every " + controller.settings.refreshIntervalMinutes + " min"
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.65
                    }
                }

                // Embedded mini map preview button on wide windows (tracks user's last selected map layer)
                Rectangle {
                    visible: root.width > 780 && root.visible
                    Layout.preferredWidth: 210
                    Layout.preferredHeight: 118
                    radius: 10
                    clip: true
                    border.color: Qt.alpha(Kirigami.Theme.textColor, 0.2)

                    NativeRadarMap {
                        id: miniMapPreview
                        anchors.fill: parent
                        controller: root.controller
                        layerId: root.controller && root.controller.settings
                            ? root.controller.settings.lastMapLayer : "radar"
                        zoomLevel: 5.5
                        compactControls: true
                        showZoomControls: false
                        enabled: false
                    }

                    Rectangle {
                        anchors.bottom: parent.bottom
                        anchors.left: parent.left
                        anchors.right: parent.right
                        height: 28
                        color: Qt.alpha("#0e131c", 0.78)

                        QQC2.Label {
                            anchors.centerIn: parent
                            text: {
                                switch (miniMapPreview.effectiveLayerId) {
                                case "satellite": return "Open IR Satellite →"
                                case "clouds": return "Open Cloud Cover →"
                                case "precip": return "Open Rain Forecast →"
                                case "snow": return "Open Snowfall Map →"
                                case "temp": return "Open Temperature Map →"
                                case "pressure": return "Open Pressure & Isobars →"
                                case "humidity": return "Open Humidity Map →"
                                case "wind": return "Open Wind Map →"
                                case "gusts": return "Open Wind Gusts →"
                                case "uv": return "Open UV Index Map →"
                                case "aqi": return "Open Air Quality Map →"
                                case "dust": return "Open Dust Plumes →"
                                case "pollen": return "Open Pollen Map →"
                                case "lightning": return "Open Live Lightning →"
                                case "storms": return "Open Storm Cells →"
                                case "fires": return "Open Active Wildfires →"
                                case "us_alerts": return "Open NWS Alerts →"
                                default: return "Open Live Moving Radar →"
                                }
                            }
                            color: "#ffffff"
                            font.pointSize: Kirigami.Theme.smallFont.pointSize
                            font.bold: true
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.openMapsRequested()
                    }
                }
            }
        }

        // Atmospheric Metrics Grid (8 balanced tiles: 4×2 on desktop)
        GridLayout {
            Layout.fillWidth: true
            columns: root.width > 860 ? 4 : 2
            rowSpacing: Kirigami.Units.smallSpacing
            columnSpacing: Kirigami.Units.smallSpacing

            WeatherMetricTile {
                Layout.fillWidth: true
                title: "Wind"
                iconName: "weather-windy"
                value: controller.formatWind(controller.currentWeather.windSpeedKmh)
                subtitle: controller.formatWindDirection(controller.currentWeather.windDirectionDeg)
                    + " • Gusts " + controller.formatWind(controller.currentWeather.windGustsKmh)
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                title: "Humidity"
                iconName: "raindrop"
                value: controller.currentWeather.humidity + "%"
                subtitle: controller.dewPointComfortLabel
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                title: "Pressure"
                iconName: "speedometer"
                value: controller.formatPressure(controller.currentWeather.pressureHpa)
                subtitle: controller.pressureTrendLabel
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                title: "UV Index"
                iconName: "weather-clear"
                value: controller.currentWeather.uvIndex.toFixed(1)
                subtitle: controller.currentWeather.uvIndex >= 6 ? "High" : (controller.currentWeather.uvIndex >= 3 ? "Moderate" : "Low")
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                title: "Visibility"
                iconName: "view-visible"
                value: controller.formatVisibility(controller.currentWeather.visibilityKm)
                subtitle: "Precip " + controller.formatPrecip(controller.currentWeather.precipitationMm)
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                title: "Air Quality (US AQI)"
                iconName: "weather-mist"
                value: controller.currentUsAqi >= 0 ? String(controller.currentUsAqi) : "—"
                subtitle: controller.currentUsAqi >= 0
                    ? (controller.currentAqiCategory + " • Click for details")
                    : "Open-Meteo CAMS"

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.aqiDetailsExpanded = !root.aqiDetailsExpanded
                }
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                title: "Daylight"
                iconName: "weather-clear"
                value: controller.todaySunrise + " / " + controller.todaySunset
                subtitle: {
                    const astro = controller.astronomyDetails
                    return astro && astro.daylightDuration && astro.daylightDuration !== "--"
                        ? (astro.daylightDuration + " • Golden hr")
                        : "Sunrise • Sunset"
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.astronomyExpanded = !root.astronomyExpanded
                }
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                title: "Moon & Stargazing"
                iconName: "weather-clear-night"
                value: {
                    const s = controller.moonPhaseLabel || ""
                    const idx = s.indexOf(" (")
                    return idx > 0 ? s.slice(0, idx) : s
                }
                subtitle: {
                    const astro = controller.astronomyDetails
                    return astro && astro.stargazingSummary
                        ? astro.stargazingSummary
                        : "Lunar cycle"
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.astronomyExpanded = !root.astronomyExpanded
                }
            }
        }

        // Expandable Air Quality & Pollen Health Breakdown
        Rectangle {
            id: aqiDrawer
            readonly property var aq: controller.airQualityDetails
            visible: root.aqiDetailsExpanded && Boolean(aq && aq.valid)
            Layout.fillWidth: true
            radius: 12
            color: Qt.alpha(Kirigami.Theme.alternateBackgroundColor, 0.72)
            border.color: Qt.alpha(Kirigami.Theme.highlightColor, 0.3)
            implicitHeight: aqiDrawerCol.implicitHeight + Kirigami.Units.largeSpacing * 2

            ColumnLayout {
                id: aqiDrawerCol
                anchors.fill: parent
                anchors.margins: Kirigami.Units.largeSpacing
                spacing: Kirigami.Units.smallSpacing

                RowLayout {
                    Layout.fillWidth: true
                    Kirigami.Heading {
                        level: 4
                        text: "Air Quality & Pollen Breakdown — " + (aqiDrawer.aq.category || "")
                    }
                    Item { Layout.fillWidth: true }
                    QQC2.Button {
                        text: "Open Live AQI Map"
                        icon.name: "globe"
                        onClicked: root.openMapsLayerRequested("aqi")
                    }
                    QQC2.ToolButton {
                        icon.name: "window-close"
                        onClicked: root.aqiDetailsExpanded = false
                    }
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: root.width > 720 ? 6 : 3
                    columnSpacing: 12
                    rowSpacing: 6

                    ColumnLayout {
                        QQC2.Label { text: "EU AQI"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label { text: (aqiDrawer.aq.euAqi >= 0 ? String(aqiDrawer.aq.euAqi) : "—"); font.bold: true }
                    }
                    ColumnLayout {
                        QQC2.Label { text: "PM2.5"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label { text: Number(aqiDrawer.aq.pm25 || 0).toFixed(1) + " µg/m³"; font.bold: true }
                    }
                    ColumnLayout {
                        QQC2.Label { text: "PM10"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label { text: Number(aqiDrawer.aq.pm10 || 0).toFixed(1) + " µg/m³"; font.bold: true }
                    }
                    ColumnLayout {
                        QQC2.Label { text: "Ozone (O₃)"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label { text: Number(aqiDrawer.aq.ozone || 0).toFixed(0) + " µg/m³"; font.bold: true }
                    }
                    ColumnLayout {
                        QQC2.Label { text: "NO₂"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label { text: Number(aqiDrawer.aq.no2 || 0).toFixed(1) + " µg/m³"; font.bold: true }
                    }
                    ColumnLayout {
                        QQC2.Label { text: "SO₂"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label { text: Number(aqiDrawer.aq.so2 || 0).toFixed(1) + " µg/m³"; font.bold: true }
                    }
                }

                Kirigami.Separator {
                    visible: Boolean(aqiDrawer.aq.hasPollen)
                    Layout.fillWidth: true
                }

                GridLayout {
                    visible: Boolean(aqiDrawer.aq.hasPollen)
                    Layout.fillWidth: true
                    columns: root.width > 720 ? 6 : 3
                    columnSpacing: 12
                    rowSpacing: 6

                    ColumnLayout {
                        visible: (aqiDrawer.aq.birch || -1) >= 0
                        QQC2.Label { text: "Birch Pollen"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label { text: Number(aqiDrawer.aq.birch || 0).toFixed(0) + " gr/m³"; font.bold: true }
                    }
                    ColumnLayout {
                        visible: (aqiDrawer.aq.grass || -1) >= 0
                        QQC2.Label { text: "Grass Pollen"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label { text: Number(aqiDrawer.aq.grass || 0).toFixed(0) + " gr/m³"; font.bold: true }
                    }
                    ColumnLayout {
                        visible: (aqiDrawer.aq.alder || -1) >= 0
                        QQC2.Label { text: "Alder Pollen"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label { text: Number(aqiDrawer.aq.alder || 0).toFixed(0) + " gr/m³"; font.bold: true }
                    }
                    ColumnLayout {
                        visible: (aqiDrawer.aq.mugwort || -1) >= 0
                        QQC2.Label { text: "Mugwort"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label { text: Number(aqiDrawer.aq.mugwort || 0).toFixed(0) + " gr/m³"; font.bold: true }
                    }
                    ColumnLayout {
                        visible: (aqiDrawer.aq.olive || -1) >= 0
                        QQC2.Label { text: "Olive Pollen"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label { text: Number(aqiDrawer.aq.olive || 0).toFixed(0) + " gr/m³"; font.bold: true }
                    }
                    ColumnLayout {
                        visible: (aqiDrawer.aq.ragweed || -1) >= 0
                        QQC2.Label { text: "Ragweed"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label { text: Number(aqiDrawer.aq.ragweed || 0).toFixed(0) + " gr/m³"; font.bold: true }
                    }
                }
            }
        }

        // Expandable Astronomy, Golden Hour, Civil Twilight & Stargazing Breakdown
        Rectangle {
            id: astroDrawer
            readonly property var astro: controller.astronomyDetails
            visible: root.astronomyExpanded && Boolean(astro)
            Layout.fillWidth: true
            radius: 12
            color: Qt.alpha(Kirigami.Theme.alternateBackgroundColor, 0.72)
            border.color: Qt.alpha("#fbbf24", 0.35)
            implicitHeight: astroDrawerCol.implicitHeight + Kirigami.Units.largeSpacing * 2

            ColumnLayout {
                id: astroDrawerCol
                anchors.fill: parent
                anchors.margins: Kirigami.Units.largeSpacing
                spacing: Kirigami.Units.smallSpacing

                RowLayout {
                    Layout.fillWidth: true
                    Kirigami.Heading {
                        level: 4
                        text: "Golden Hour, Civil Twilight & Night Sky"
                    }
                    Item { Layout.fillWidth: true }
                    QQC2.ToolButton {
                        icon.name: "window-close"
                        onClicked: root.astronomyExpanded = false
                    }
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: root.width > 760 ? 5 : 2
                    columnSpacing: 14
                    rowSpacing: 8

                    ColumnLayout {
                        spacing: 1
                        QQC2.Label { text: "Daylight"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label { text: astroDrawer.astro.daylightDuration || "--"; font.bold: true }
                        QQC2.Label {
                            visible: Boolean(astroDrawer.astro.daylightDelta)
                            text: astroDrawer.astro.daylightDelta || ""
                            font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                            opacity: 0.7
                        }
                    }
                    ColumnLayout {
                        spacing: 1
                        QQC2.Label { text: "Morning Golden Hour"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label { text: astroDrawer.astro.goldenHourAm || "--"; font.bold: true; color: "#fbbf24" }
                        QQC2.Label {
                            text: "Civil dawn " + (astroDrawer.astro.civilDawn || "--:--")
                            font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                            opacity: 0.7
                        }
                    }
                    ColumnLayout {
                        spacing: 1
                        QQC2.Label { text: "Evening Golden Hour"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label { text: astroDrawer.astro.goldenHourPm || "--"; font.bold: true; color: "#fb923c" }
                        QQC2.Label {
                            text: "Civil dusk " + (astroDrawer.astro.civilDusk || "--:--")
                            font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                            opacity: 0.7
                        }
                    }
                    ColumnLayout {
                        spacing: 1
                        QQC2.Label { text: "Lunar Phase"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label {
                            text: (astroDrawer.astro.moonGlyph || "") + " " + (astroDrawer.astro.moonName || "")
                            font.bold: true
                        }
                        QQC2.Label {
                            text: (astroDrawer.astro.moonIllumination !== undefined ? astroDrawer.astro.moonIllumination : 0) + "% illuminated"
                            font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                            opacity: 0.7
                        }
                    }
                    ColumnLayout {
                        spacing: 1
                        QQC2.Label { text: "Stargazing Tonight"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                        QQC2.Label {
                            text: astroDrawer.astro.stargazingSummary || "--"
                            font.bold: true
                            color: (astroDrawer.astro.stargazingStars || 0) >= 4 ? "#4ade80" : Kirigami.Theme.textColor
                        }
                        QQC2.Label {
                            text: (astroDrawer.astro.nightCloudCover !== undefined ? astroDrawer.astro.nightCloudCover : 0) + "% night clouds"
                            font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                            opacity: 0.7
                        }
                    }
                }
            }
        }

        // Google Weather-Style Interactive 24h/48h Chart (Temp + Day/Night, Precip Type, Wind Gauge, Multi-Model)
        WeatherTrendChart {
            Layout.fillWidth: true
            controller: root.controller
        }

        // Hourly strip
        Kirigami.Heading {
            level: 3
            text: "Hourly Forecast"
        }

        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: 112
            orientation: ListView.Horizontal
            spacing: 8
            clip: true
            model: controller.hourlyModel

            delegate: Rectangle {
                required property string hourLabel
                required property int temperatureDisplay
                required property int precipitationProb
                required property double windSpeedKmh
                required property string iconName

                width: 78
                height: 108
                radius: 10
                color: Qt.alpha(Kirigami.Theme.alternateBackgroundColor, 0.72)
                border.color: Qt.alpha(Kirigami.Theme.textColor, 0.1)

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 2

                    QQC2.Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: hourLabel
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.75
                    }
                    Kirigami.Icon {
                        Layout.alignment: Qt.AlignHCenter
                        source: iconName
                        implicitWidth: 28
                        implicitHeight: 28
                    }
                    QQC2.Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: temperatureDisplay + "°"
                        font.bold: true
                    }
                    QQC2.Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: precipitationProb > 0 ? ("💧 " + precipitationProb + "%") : controller.formatWind(windSpeedKmh)
                        font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                        opacity: precipitationProb > 0 ? 0.95 : 0.6
                        color: precipitationProb > 0 ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                    }
                }
            }
        }

        // 10-Day Forecast with temperature range bars & expandable daily details
        RowLayout {
            Layout.fillWidth: true
            Kirigami.Heading {
                level: 3
                text: "10-Day Forecast"
            }
            Item { Layout.fillWidth: true }
            QQC2.Label {
                text: "Click any day for details"
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                opacity: 0.6
            }
        }

        Rectangle {
            Layout.fillWidth: true
            radius: 12
            color: Qt.alpha(Kirigami.Theme.alternateBackgroundColor, 0.6)
            border.color: Qt.alpha(Kirigami.Theme.textColor, 0.1)
            implicitHeight: dailyCol.implicitHeight + Kirigami.Units.largeSpacing * 2

            ColumnLayout {
                id: dailyCol
                anchors.fill: parent
                anchors.margins: Kirigami.Units.largeSpacing
                spacing: 4

                Repeater {
                    model: controller.dailyModel

                    delegate: Rectangle {
                        id: dayRow
                        required property int index
                        required property string dayLabel
                        required property string shortDate
                        required property string iconName
                        required property string conditionText
                        required property int tempMinDisplay
                        required property int tempMaxDisplay
                        required property int precipitationProb
                        required property double precipitationSumMm
                        required property double windSpeedMaxKmh
                        required property double uvIndexMax
                        required property string sunrise
                        required property string sunset

                        readonly property bool expanded: root.expandedDayIndex === index

                        Layout.fillWidth: true
                        implicitHeight: dayRowCol.implicitHeight + 12
                        radius: 8
                        color: expanded
                            ? Qt.alpha(Kirigami.Theme.highlightColor, 0.14)
                            : (index % 2 === 0 ? Qt.alpha(Kirigami.Theme.backgroundColor, 0.45) : "transparent")
                        border.color: expanded ? Qt.alpha(Kirigami.Theme.highlightColor, 0.35) : "transparent"

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.expandedDayIndex = (root.expandedDayIndex === dayRow.index ? -1 : dayRow.index)
                        }

                        ColumnLayout {
                            id: dayRowCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 36
                                spacing: 12

                                ColumnLayout {
                                    Layout.preferredWidth: 96
                                    spacing: 0
                                    QQC2.Label {
                                        text: dayLabel
                                        font.bold: index === 0 || dayRow.expanded
                                    }
                                    QQC2.Label {
                                        text: shortDate
                                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                                        opacity: 0.6
                                    }
                                }

                                Kirigami.Icon {
                                    source: iconName
                                    implicitWidth: 26
                                    implicitHeight: 26
                                }

                                QQC2.Label {
                                    Layout.preferredWidth: 130
                                    visible: root.width > 680
                                    text: conditionText
                                    elide: Text.ElideRight
                                    opacity: 0.8
                                }

                                QQC2.Label {
                                    Layout.preferredWidth: 46
                                    text: precipitationProb > 0 ? ("💧 " + precipitationProb + "%") : ""
                                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                                    color: Kirigami.Theme.highlightColor
                                }

                                QQC2.Label {
                                    Layout.preferredWidth: 36
                                    horizontalAlignment: Text.AlignRight
                                    text: tempMinDisplay + "°"
                                    opacity: 0.7
                                }

                                // Visual temperature range bar
                                Item {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 70
                                    implicitHeight: 8

                                    readonly property real span: Math.max(1, controller.dailyModel.periodMaxTemp - controller.dailyModel.periodMinTemp)
                                    readonly property real leftFrac: Math.max(0, Math.min(1, (tempMinDisplay - controller.dailyModel.periodMinTemp) / span))
                                    readonly property real rightFrac: Math.max(leftFrac + 0.06, Math.min(1, (tempMaxDisplay - controller.dailyModel.periodMinTemp) / span))

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 4
                                        color: Qt.alpha(Kirigami.Theme.textColor, 0.12)
                                    }
                                    Rectangle {
                                        x: parent.width * parent.leftFrac
                                        width: Math.max(8, parent.width * (parent.rightFrac - parent.leftFrac))
                                        height: parent.height
                                        radius: 4
                                        gradient: Gradient {
                                            orientation: Gradient.Horizontal
                                            GradientStop { position: 0.0; color: "#38bdf8" }
                                            GradientStop { position: 1.0; color: "#f97316" }
                                        }
                                    }
                                }

                                QQC2.Label {
                                    Layout.preferredWidth: 36
                                    horizontalAlignment: Text.AlignRight
                                    text: tempMaxDisplay + "°"
                                    font.bold: true
                                }

                                Kirigami.Icon {
                                    source: dayRow.expanded ? "arrow-up" : "arrow-down"
                                    implicitWidth: 14
                                    implicitHeight: 14
                                    opacity: 0.55
                                }
                            }

                            // Expandable daily detail strip
                            Rectangle {
                                visible: dayRow.expanded
                                Layout.fillWidth: true
                                Layout.bottomMargin: 4
                                radius: 6
                                color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.55)
                                implicitHeight: detailGrid.implicitHeight + 12

                                GridLayout {
                                    id: detailGrid
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    columns: root.width > 680 ? 4 : 2
                                    columnSpacing: 14
                                    rowSpacing: 6

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1
                                        QQC2.Label { text: "Precipitation"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                                        QQC2.Label {
                                            text: controller.formatPrecip(dayRow.precipitationSumMm) + " (" + dayRow.precipitationProb + "%)"
                                            font.bold: true
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1
                                        QQC2.Label { text: "Max Wind"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                                        QQC2.Label {
                                            text: controller.formatWind(dayRow.windSpeedMaxKmh)
                                            font.bold: true
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1
                                        QQC2.Label { text: "Peak UV"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                                        QQC2.Label {
                                            text: dayRow.uvIndexMax.toFixed(1)
                                            font.bold: true
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1
                                        QQC2.Label { text: "Sun"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                                        QQC2.Label {
                                            text: dayRow.sunrise + " – " + dayRow.sunset
                                            font.bold: true
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
