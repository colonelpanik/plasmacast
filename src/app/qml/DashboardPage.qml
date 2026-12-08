import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.quickcharts as Charts
import org.kde.quickcharts.controls as ChartControls
import org.colonelpanik.plasmacast.core

Kirigami.ScrollablePage {
    id: root

    required property WeatherController controller
    signal openMapsRequested()
    signal openCitiesRequested()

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

                    QQC2.Label {
                        text: "Source: " + (controller.currentWeather.providerName || "Open-Meteo")
                            + "  •  Last updated " + controller.lastUpdatedLabel
                            + "  •  Auto-refresh every " + controller.settings.refreshIntervalMinutes + " min"
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.65
                    }
                }

                // Embedded mini radar preview button on wide windows
                Rectangle {
                    visible: root.width > 780 && root.visible
                    Layout.preferredWidth: 210
                    Layout.preferredHeight: 118
                    radius: 10
                    clip: true
                    border.color: Qt.alpha(Kirigami.Theme.textColor, 0.2)

                    NativeRadarMap {
                        anchors.fill: parent
                        controller: root.controller
                        zoomLevel: 5.5
                        compactControls: true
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
                            text: "Open Live Moving Radar →"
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

        // Atmospheric Metrics Grid
        GridLayout {
            Layout.fillWidth: true
            columns: root.width > 860 ? 6 : (root.width > 560 ? 3 : 2)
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
                subtitle: "Dew pt " + controller.formatTemp(controller.currentWeather.dewPointC)
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                title: "Pressure"
                iconName: "speedometer"
                value: controller.formatPressure(controller.currentWeather.pressureHpa)
                subtitle: "Cloud cover " + controller.currentWeather.cloudCover + "%"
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
                title: "Daylight"
                iconName: "weather-clear"
                value: controller.todaySunrise
                subtitle: "Sunset " + controller.todaySunset
            }
        }

        // 24-Hour Temperature & Precipitation Chart (KF6QuickCharts)
        Rectangle {
            Layout.fillWidth: true
            radius: 12
            color: Qt.alpha(Kirigami.Theme.alternateBackgroundColor, 0.65)
            border.color: Qt.alpha(Kirigami.Theme.textColor, 0.1)
            implicitHeight: 240

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Kirigami.Units.largeSpacing
                spacing: Kirigami.Units.smallSpacing

                RowLayout {
                    Layout.fillWidth: true
                    Kirigami.Heading {
                        level: 4
                        text: "24-Hour Temperature & Precipitation Trend"
                    }
                    Item { Layout.fillWidth: true }
                    RowLayout {
                        spacing: 12
                        RowLayout {
                            spacing: 4
                            Rectangle { Layout.preferredWidth: 10; Layout.preferredHeight: 10; radius: 5; color: Kirigami.Theme.highlightColor }
                            QQC2.Label {
                                text: controller.settings.isImperial ? "Temp (°F)" : "Temp (°C)"
                                font.pointSize: Kirigami.Theme.smallFont.pointSize
                            }
                        }
                        RowLayout {
                            spacing: 4
                            Rectangle { Layout.preferredWidth: 10; Layout.preferredHeight: 10; radius: 2; color: "#4cc9f0" }
                            QQC2.Label {
                                text: "Precip (%)"
                                font.pointSize: Kirigami.Theme.smallFont.pointSize
                            }
                        }
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    Charts.BarChart {
                        anchors.fill: parent
                        anchors.leftMargin: 36
                        anchors.bottomMargin: 22
                        yRange.from: 0
                        yRange.to: 100
                        yRange.automatic: false
                        barWidth: 10
                        spacing: 4
                        opacity: 0.45
                        colorSource: Charts.SingleValueSource { value: "#4cc9f0" }
                        valueSources: [
                            Charts.ArraySource {
                                array: controller.hourlyChartPrecipProb
                            }
                        ]
                    }

                    Charts.LineChart {
                        id: tempChart
                        anchors.fill: parent
                        anchors.leftMargin: 36
                        anchors.bottomMargin: 22
                        smooth: true
                        lineWidth: 2.5
                        fillOpacity: 0.14
                        colorSource: Charts.SingleValueSource { value: Kirigami.Theme.highlightColor }
                        valueSources: [
                            Charts.ArraySource {
                                array: controller.hourlyChartTemps
                            }
                        ]
                    }

                    ChartControls.AxisLabels {
                        anchors.left: parent.left
                        anchors.top: tempChart.top
                        anchors.bottom: tempChart.bottom
                        width: 32
                        direction: ChartControls.AxisLabels.VerticalBottomTop
                        source: Charts.ChartAxisSource {
                            chart: tempChart
                            axis: Charts.ChartAxisSource.YAxis
                            itemCount: 4
                        }
                        delegate: QQC2.Label {
                            text: Math.round(ChartControls.AxisLabels.label) + "°"
                            font.pointSize: Kirigami.Theme.smallFont.pointSize
                            opacity: 0.7
                        }
                    }

                    RowLayout {
                        anchors.left: tempChart.left
                        anchors.right: tempChart.right
                        anchors.bottom: parent.bottom
                        height: 18

                        Repeater {
                            model: 6
                            delegate: QQC2.Label {
                                required property int index
                                Layout.fillWidth: true
                                horizontalAlignment: index === 0 ? Text.AlignLeft : (index === 5 ? Text.AlignRight : Text.AlignHCenter)
                                text: {
                                    const arr = controller.hourlyChartLabels
                                    if (!arr || arr.length === 0) return ""
                                    const idx = Math.min(arr.length - 1, Math.round(index * (arr.length - 1) / 5))
                                    return arr[idx]
                                }
                                font.pointSize: Kirigami.Theme.smallFont.pointSize
                                opacity: 0.7
                            }
                        }
                    }
                }
            }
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

        // 10-Day Forecast with temperature range bars
        Kirigami.Heading {
            level: 3
            text: "10-Day Forecast"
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
                        required property int index
                        required property string dayLabel
                        required property string shortDate
                        required property string iconName
                        required property string conditionText
                        required property int tempMinDisplay
                        required property int tempMaxDisplay
                        required property int precipitationProb

                        Layout.fillWidth: true
                        implicitHeight: 44
                        radius: 8
                        color: index % 2 === 0
                            ? Qt.alpha(Kirigami.Theme.backgroundColor, 0.45)
                            : "transparent"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 12

                            ColumnLayout {
                                Layout.preferredWidth: 96
                                spacing: 0
                                QQC2.Label {
                                    text: dayLabel
                                    font.bold: index === 0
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
                        }
                    }
                }
            }
        }
    }
}
