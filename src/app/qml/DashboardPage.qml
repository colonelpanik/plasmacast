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

        // Severe Weather Alerts Collapsible Banner (shared with Plasma widget)
        AlertsBanner {
            Layout.fillWidth: true
            controller: root.controller
        }

        // Hero Current Conditions Card
        Rectangle {
            Layout.fillWidth: true
            radius: ThemeTokens.radiusHero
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
                        radius: ThemeTokens.radiusSm
                        color: Qt.alpha(ThemeTokens.precipRain, 0.2)
                        border.color: Qt.alpha(ThemeTokens.precipRain, 0.45)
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
                                            color: modelData.isSnow ? ThemeTokens.precipSnow : ThemeTokens.precipRain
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

                // Embedded mini map preview button on wide windows
                Rectangle {
                    visible: root.width > 780 && root.visible
                    Layout.preferredWidth: 210
                    Layout.preferredHeight: 118
                    radius: ThemeTokens.radiusMd
                    clip: true
                    border.color: ThemeTokens.subtleBorder(0.2)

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
                            text: root.controller ? root.controller.openActionLabelForLayer(miniMapPreview.effectiveLayerId) : "Open Live Moving Radar →"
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
        AqiDetailsDrawer {
            Layout.fillWidth: true
            controller: root.controller
            expanded: root.aqiDetailsExpanded
            onOpenAqiMapRequested: root.openMapsLayerRequested("aqi")
            onCloseRequested: root.aqiDetailsExpanded = false
        }

        // Expandable Astronomy, Golden Hour, Civil Twilight & Stargazing Breakdown
        AstronomyDrawer {
            Layout.fillWidth: true
            controller: root.controller
            expanded: root.astronomyExpanded
            onCloseRequested: root.astronomyExpanded = false
        }

        // Interactive 24h/48h Chart (Temp + Day/Night, Precip Type, Wind Gauge, Multi-Model)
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

            delegate: SurfaceCard {
                required property string hourLabel
                required property int temperatureDisplay
                required property int precipitationProb
                required property double windSpeedKmh
                required property string iconName

                width: 78
                height: 108
                radius: ThemeTokens.radiusMd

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

        DailyForecastCard {
            Layout.fillWidth: true
            controller: root.controller
        }
    }
}
