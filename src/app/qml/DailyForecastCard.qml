import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

SurfaceCard {
    id: root

    required property WeatherController controller
    property int expandedDayIndex: -1

    fillAlpha: 0.6
    implicitHeight: dailyCol.implicitHeight + Kirigami.Units.largeSpacing * 2

    ColumnLayout {
        id: dailyCol
        anchors.fill: parent
        anchors.margins: Kirigami.Units.largeSpacing
        spacing: 4

        Repeater {
            model: root.controller ? root.controller.dailyModel : null

            delegate: Rectangle {
                id: dayRow
                required property int index
                required property string dayLabel
                required property string shortDate
                required property string iconName
                required property string conditionText
                required property double tempMinC
                required property double tempMaxC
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
                clip: true
                implicitHeight: headerRow.implicitHeight
                    + (dayRow.expanded ? (detailBox.implicitHeight + 12) : 0)
                    + 12
                radius: 8
                color: expanded
                    ? Qt.alpha(Kirigami.Theme.highlightColor, 0.14)
                    : (index % 2 === 0 ? Qt.alpha(Kirigami.Theme.backgroundColor, 0.45) : "transparent")
                border.color: expanded ? Qt.alpha(Kirigami.Theme.highlightColor, 0.35) : "transparent"

                Behavior on implicitHeight {
                    NumberAnimation {
                        duration: ThemeTokens.animDuration(220)
                        easing.type: Easing.OutCubic
                    }
                }
                Behavior on color { ColorAnimation { duration: ThemeTokens.animDuration(160) } }
                Behavior on border.color { ColorAnimation { duration: ThemeTokens.animDuration(160) } }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.expandedDayIndex = (root.expandedDayIndex === dayRow.index ? -1 : dayRow.index)
                }

                ColumnLayout {
                    id: dayRowCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.topMargin: 6
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8

                    RowLayout {
                        id: headerRow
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
                            visible: root.width > 660
                            text: conditionText
                            elide: Text.ElideRight
                            opacity: 0.8
                        }

                        RowLayout {
                            Layout.preferredWidth: 48
                            spacing: 3
                            Kirigami.Icon {
                                visible: precipitationProb > 0
                                source: "qrc:/plasmacast/icons/glyph-drop.svg"
                                isMask: true
                                color: Kirigami.Theme.highlightColor
                                implicitWidth: 11
                                implicitHeight: 11
                            }
                            QQC2.Label {
                                text: precipitationProb > 0 ? (precipitationProb + "%") : ""
                                font.pointSize: Kirigami.Theme.smallFont.pointSize
                                color: Kirigami.Theme.highlightColor
                            }
                        }

                        QQC2.Label {
                            Layout.preferredWidth: 36
                            horizontalAlignment: Text.AlignRight
                            text: tempMinDisplay + "°"
                            opacity: 0.7
                        }

                        Item {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 70
                            implicitHeight: 8

                            readonly property real span: Math.max(1, root.controller.dailyModel.periodMaxTemp - root.controller.dailyModel.periodMinTemp)
                            readonly property real leftFrac: Math.max(0, Math.min(1, (tempMinDisplay - root.controller.dailyModel.periodMinTemp) / span))
                            readonly property real rightFrac: Math.max(leftFrac + 0.06, Math.min(1, (tempMaxDisplay - root.controller.dailyModel.periodMinTemp) / span))

                            Rectangle {
                                anchors.fill: parent
                                radius: 4
                                color: ThemeTokens.subtleBorder(0.12)
                            }
                            Rectangle {
                                x: parent.width * parent.leftFrac
                                width: Math.max(8, parent.width * (parent.rightFrac - parent.leftFrac))
                                height: parent.height
                                radius: 4
                                gradient: Gradient {
                                    orientation: Gradient.Horizontal
                                    GradientStop { position: 0.0; color: ThemeTokens.tempColor(dayRow.tempMinC) }
                                    GradientStop { position: 0.5; color: ThemeTokens.tempColor((dayRow.tempMinC + dayRow.tempMaxC) * 0.5) }
                                    GradientStop { position: 1.0; color: ThemeTokens.tempColor(dayRow.tempMaxC) }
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
                            source: "arrow-down"
                            implicitWidth: 14
                            implicitHeight: 14
                            opacity: 0.55
                            rotation: dayRow.expanded ? 180 : 0
                            Behavior on rotation {
                                NumberAnimation {
                                    duration: ThemeTokens.animDuration(200)
                                    easing.type: Easing.OutCubic
                                }
                            }
                        }
                    }

                    Rectangle {
                        id: detailBox
                        visible: dayRow.expanded || opacity > 0.01
                        opacity: dayRow.expanded ? 1.0 : 0.0
                        Layout.fillWidth: true
                        Layout.bottomMargin: 4
                        radius: ThemeTokens.radiusSm
                        color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.55)
                        implicitHeight: detailGrid.implicitHeight + 12
                        Behavior on opacity {
                            NumberAnimation { duration: ThemeTokens.animDuration(180) }
                        }

                        GridLayout {
                            id: detailGrid
                            anchors.fill: parent
                            anchors.margins: 8
                            columns: root.width > 660 ? 4 : 2
                            columnSpacing: 14
                            rowSpacing: 6

                            Repeater {
                                model: [
                                    { label: "Precipitation", value: root.controller.formatPrecip(dayRow.precipitationSumMm) + " (" + dayRow.precipitationProb + "%)" },
                                    { label: "Max Wind", value: root.controller.formatWind(dayRow.windSpeedMaxKmh) },
                                    { label: "Peak UV", value: dayRow.uvIndexMax.toFixed(1) },
                                    { label: "Sun", value: dayRow.sunrise + " – " + dayRow.sunset }
                                ]
                                delegate: ColumnLayout {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    spacing: 1
                                    QQC2.Label { text: modelData.label; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                                    QQC2.Label { text: modelData.value; font.bold: true }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
