import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PlasmaComponents
import org.colonelpanik.plasmacast.core

Flickable {
    id: root

    required property WeatherController controller

    clip: true
    contentWidth: width
    contentHeight: overviewCol.implicitHeight + Kirigami.Units.largeSpacing
    boundsBehavior: Flickable.StopAtBounds

    ColumnLayout {
        id: overviewCol
        width: parent.width
        spacing: Kirigami.Units.smallSpacing

        AlertsBanner {
            Layout.fillWidth: true
            controller: root.controller
            compact: true
            onOpenFullAppRequested: root.controller.openFullApp("dashboard")
        }

        // Weather- & Time-Responsive Living Hero Card
        HeroAtmosphericBackdrop {
            Layout.fillWidth: true
            compact: true
            wmoCode: root.controller.currentWeather.wmoCode
            isDay: root.controller.currentWeather.isDay
            validWeather: root.controller.currentWeather.valid
            implicitHeight: heroRow.implicitHeight + Kirigami.Units.largeSpacing * 2

            RowLayout {
                id: heroRow
                anchors.fill: parent
                anchors.margins: Kirigami.Units.largeSpacing
                spacing: Kirigami.Units.largeSpacing

                Kirigami.Icon {
                    source: root.controller.currentWeather.valid
                        ? root.controller.currentWeather.iconName
                        : "weather-few-clouds"
                    Layout.preferredWidth: 56
                    Layout.preferredHeight: 56
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    PlasmaComponents.Label {
                        text: root.controller.currentWeather.valid
                            ? root.controller.formatTemp(root.controller.currentWeather.temperatureC)
                            : "--°"
                        font.pointSize: Math.round(Kirigami.Theme.defaultFont.pointSize * 2.2)
                        font.bold: true
                    }

                    PlasmaComponents.Label {
                        text: root.controller.currentWeather.valid
                            ? root.controller.currentWeather.conditionText
                            : (root.controller.loading ? "Loading forecast..." : "No data")
                        font.bold: true
                        opacity: 0.9
                    }

                    PlasmaComponents.Label {
                        visible: root.controller.currentWeather.valid
                        text: "Feels " + root.controller.formatTemp(root.controller.currentWeather.feelsLikeC)
                            + "  •  H: " + root.controller.formatTemp(root.controller.todayHighC, false)
                            + "  L: " + root.controller.formatTemp(root.controller.todayLowC, false)
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.75
                    }

                    Rectangle {
                        visible: root.controller.nextPrecipSummary !== ""
                        radius: 5
                        color: Qt.alpha(ThemeTokens.precipRain, 0.22)
                        border.color: Qt.alpha(ThemeTokens.precipRain, 0.45)
                        implicitWidth: widgetPrecipRow.implicitWidth + 12
                        implicitHeight: widgetPrecipRow.implicitHeight + 4
                        RowLayout {
                            id: widgetPrecipRow
                            anchors.centerIn: parent
                            spacing: 4
                            Kirigami.Icon {
                                source: "qrc:/plasmacast/icons/glyph-drop.svg"
                                isMask: true
                                color: ThemeTokens.precipRain
                                implicitWidth: 10
                                implicitHeight: 10
                            }
                            PlasmaComponents.Label {
                                text: root.controller.nextPrecipSummary
                                font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                                font.bold: true
                            }
                        }
                    }
                }
            }
        }

        // Key metrics grid
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            rowSpacing: Kirigami.Units.smallSpacing
            columnSpacing: Kirigami.Units.smallSpacing

            WeatherMetricTile {
                Layout.fillWidth: true
                Layout.fillHeight: true
                title: "Wind"
                iconName: "qrc:/plasmacast/icons/layer-wind.svg"
                value: root.controller.formatWind(root.controller.currentWeather.windSpeedKmh)
                subtitle: root.controller.formatWindDirection(root.controller.currentWeather.windDirectionDeg)
                    + " • Gusts " + root.controller.formatWind(root.controller.currentWeather.windGustsKmh)
                trailingVisual: WindCompassMini {
                    directionDeg: root.controller.currentWeather.windDirectionDeg
                    implicitWidth: 28
                    implicitHeight: 28
                }
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                Layout.fillHeight: true
                title: "Humidity"
                iconName: "qrc:/plasmacast/icons/layer-humidity.svg"
                value: root.controller.currentWeather.humidity + "%"
                subtitle: root.controller.dewPointComfortLabel
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                Layout.fillHeight: true
                title: "Pressure"
                iconName: "qrc:/plasmacast/icons/layer-pressure.svg"
                value: root.controller.formatPressure(root.controller.currentWeather.pressureHpa)
                subtitle: root.controller.pressureTrendLabel
                trailingVisual: BarometerArcMini {
                    pressureHpa: root.controller.currentWeather.pressureHpa
                    trendLabel: root.controller.pressureTrendLabel
                    implicitWidth: 32
                    implicitHeight: 22
                }
            }
            WeatherMetricTile {
                Layout.fillWidth: true
                Layout.fillHeight: true
                title: "UV & Sun"
                iconName: "qrc:/plasmacast/icons/layer-uv.svg"
                value: "UV " + root.controller.currentWeather.uvIndex.toFixed(1)
                subtitle: root.controller.todaySunrise + " – " + root.controller.todaySunset
            }
        }

        // Hourly strip
        PlasmaComponents.Label {
            text: "Hourly Forecast"
            font.bold: true
            Layout.topMargin: 4
        }

        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: 98
            orientation: ListView.Horizontal
            spacing: 6
            clip: true
            model: root.controller.hourlyModel

            delegate: SurfaceCard {
                required property string hourLabel
                required property int temperatureDisplay
                required property int precipitationProb
                required property string iconName

                width: 66
                height: 94
                radius: 8
                fillAlpha: 0.7
                borderAlpha: 0.08

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 4
                    spacing: 1

                    PlasmaComponents.Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: hourLabel
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.75
                    }
                    Kirigami.Icon {
                        Layout.alignment: Qt.AlignHCenter
                        source: iconName
                        implicitWidth: 22
                        implicitHeight: 22
                    }
                    PlasmaComponents.Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: temperatureDisplay + "°"
                        font.bold: true
                    }
                    PlasmaComponents.Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: precipitationProb > 0 ? (precipitationProb + "%") : ""
                        font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                        color: Kirigami.Theme.highlightColor
                    }
                }
            }
        }

        // 7-Day forecast
        PlasmaComponents.Label {
            text: "7-Day Forecast"
            font.bold: true
            Layout.topMargin: 4
        }

        Repeater {
            model: root.controller.dailyModel

            delegate: Rectangle {
                required property int index
                required property string dayLabel
                required property string iconName
                required property int tempMinDisplay
                required property int tempMaxDisplay
                required property int precipitationProb

                visible: index < 7
                Layout.fillWidth: true
                implicitHeight: 36
                radius: ThemeTokens.radiusSm
                color: index % 2 === 0
                    ? ThemeTokens.cardFill(0.45)
                    : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    spacing: 8

                    PlasmaComponents.Label {
                        Layout.preferredWidth: 74
                        text: dayLabel
                        font.bold: index === 0
                        elide: Text.ElideRight
                    }
                    Kirigami.Icon {
                        source: iconName
                        implicitWidth: 22
                        implicitHeight: 22
                    }
                    PlasmaComponents.Label {
                        Layout.preferredWidth: 38
                        text: precipitationProb > 0 ? (precipitationProb + "%") : ""
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        color: Kirigami.Theme.highlightColor
                    }
                    Item { Layout.fillWidth: true }
                    PlasmaComponents.Label {
                        text: tempMinDisplay + "°"
                        opacity: 0.65
                        Layout.preferredWidth: 34
                        horizontalAlignment: Text.AlignRight
                    }
                    PlasmaComponents.Label {
                        text: tempMaxDisplay + "°"
                        font.bold: true
                        Layout.preferredWidth: 34
                        horizontalAlignment: Text.AlignRight
                    }
                }
            }
        }

        PlasmaComponents.Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignRight
            text: (root.controller.currentUsAqi >= 0 ? ("AQI " + root.controller.currentUsAqi + " • ") : "")
                + root.controller.moonPhaseLabel
                + " • Updated " + root.controller.lastUpdatedLabel
            font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
            opacity: 0.62
            elide: Text.ElideRight
        }
    }
}
