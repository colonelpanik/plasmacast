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

        // Weather- & Time-Responsive Living Hero Card
        HeroAtmosphericBackdrop {
            Layout.fillWidth: true
            wmoCode: controller.currentWeather.wmoCode
            isDay: controller.currentWeather.isDay
            validWeather: controller.currentWeather.valid
            implicitHeight: heroLayout.implicitHeight + Kirigami.Units.largeSpacing * 3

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
                Layout.fillHeight: true
                title: "Wind"
                iconName: "qrc:/plasmacast/icons/layer-wind.svg"
                value: controller.formatWind(controller.currentWeather.windSpeedKmh)
                subtitle: controller.formatWindDirection(controller.currentWeather.windDirectionDeg)
                    + " • Gusts " + controller.formatWind(controller.currentWeather.windGustsKmh)
                trailingVisual: WindCompassMini {
                    directionDeg: controller.currentWeather.windDirectionDeg
                }
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                Layout.fillHeight: true
                title: "Humidity"
                iconName: "qrc:/plasmacast/icons/layer-humidity.svg"
                value: controller.currentWeather.humidity + "%"
                subtitle: controller.dewPointComfortLabel
                footerVisual: ScaleBarMini {
                    fraction: Math.max(0, Math.min(1, controller.currentWeather.humidity / 100.0))
                    stops: [
                        { pos: 0.0, color: "#94a3b8" },
                        { pos: 0.45, color: "#38bdf8" },
                        { pos: 0.78, color: "#2dd4bf" },
                        { pos: 1.0, color: "#6366f1" }
                    ]
                }
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                Layout.fillHeight: true
                title: "Pressure"
                iconName: "qrc:/plasmacast/icons/layer-pressure.svg"
                value: controller.formatPressure(controller.currentWeather.pressureHpa)
                subtitle: controller.pressureTrendLabel
                trailingVisual: BarometerArcMini {
                    pressureHpa: controller.currentWeather.pressureHpa
                    trendLabel: controller.pressureTrendLabel
                }
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                Layout.fillHeight: true
                title: "UV Index"
                iconName: "qrc:/plasmacast/icons/layer-uv.svg"
                value: controller.currentWeather.uvIndex.toFixed(1)
                subtitle: controller.currentWeather.uvIndex >= 6 ? "High" : (controller.currentWeather.uvIndex >= 3 ? "Moderate" : "Low")
                footerVisual: ScaleBarMini {
                    fraction: Math.max(0, Math.min(1, controller.currentWeather.uvIndex / 11.0))
                    stops: [
                        { pos: 0.0, color: "#22c55e" },
                        { pos: 0.27, color: "#facc15" },
                        { pos: 0.55, color: "#f97316" },
                        { pos: 0.80, color: "#ef4444" },
                        { pos: 1.0, color: "#a855f7" }
                    ]
                }
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                Layout.fillHeight: true
                title: "Visibility"
                iconName: "view-visible"
                value: controller.formatVisibility(controller.currentWeather.visibilityKm)
                subtitle: "Precip " + controller.formatPrecip(controller.currentWeather.precipitationMm)
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                Layout.fillHeight: true
                title: "Air Quality (US AQI)"
                iconName: "qrc:/plasmacast/icons/layer-aqi.svg"
                value: controller.currentUsAqi >= 0 ? String(controller.currentUsAqi) : "—"
                subtitle: controller.currentUsAqi >= 0
                    ? controller.currentAqiCategory
                    : "Open-Meteo CAMS"
                clickable: true
                onClicked: root.aqiDetailsExpanded = !root.aqiDetailsExpanded
                footerVisual: ScaleBarMini {
                    valid: controller.currentUsAqi >= 0
                    fraction: Math.max(0, Math.min(1, controller.currentUsAqi / 200.0))
                    stops: [
                        { pos: 0.0, color: "#22c55e" },
                        { pos: 0.25, color: "#eab308" },
                        { pos: 0.50, color: "#f97316" },
                        { pos: 0.75, color: "#ef4444" },
                        { pos: 1.0, color: "#9333ea" }
                    ]
                }
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                Layout.fillHeight: true
                title: "Daylight"
                iconName: "qrc:/plasmacast/icons/glyph-sun.svg"
                value: controller.todaySunrise + " / " + controller.todaySunset
                subtitle: {
                    const astro = controller.astronomyDetails
                    return astro && astro.daylightDuration && astro.daylightDuration !== "--"
                        ? (astro.daylightDuration + " • Golden hr")
                        : "Sunrise • Sunset"
                }
                clickable: true
                onClicked: root.astronomyExpanded = !root.astronomyExpanded
                footerVisual: SolarArcMini {
                    progress: controller.astronomyDetails && typeof controller.astronomyDetails.daylightProgress === "number"
                        ? controller.astronomyDetails.daylightProgress : -1.0
                    goldenFraction: controller.astronomyDetails && typeof controller.astronomyDetails.goldenHourFraction === "number"
                        ? controller.astronomyDetails.goldenHourFraction : 0.14
                }
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                Layout.fillHeight: true
                title: "Moon & Stargazing"
                iconName: "qrc:/plasmacast/icons/glyph-moon.svg"
                value: {
                    const astro = controller.astronomyDetails
                    if (astro && astro.moonName) {
                        return astro.moonName
                    }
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
                clickable: true
                onClicked: root.astronomyExpanded = !root.astronomyExpanded
                trailingVisual: LunarDiscMini {
                    phaseFraction: controller.astronomyDetails && typeof controller.astronomyDetails.moonPhaseFraction === "number"
                        ? controller.astronomyDetails.moonPhaseFraction : 0.0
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
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 3
                        Kirigami.Icon {
                            visible: precipitationProb > 0
                            source: "qrc:/plasmacast/icons/glyph-drop.svg"
                            isMask: true
                            color: Kirigami.Theme.highlightColor
                            implicitWidth: 10
                            implicitHeight: 10
                        }
                        QQC2.Label {
                            text: precipitationProb > 0 ? (precipitationProb + "%") : controller.formatWind(windSpeedKmh)
                            font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                            opacity: precipitationProb > 0 ? 0.95 : 0.6
                            color: precipitationProb > 0 ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                        }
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
