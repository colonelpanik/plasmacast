import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PlasmaComponents
import org.colonelpanik.plasmacast.core

ColumnLayout {
    id: root

    required property WeatherController controller
    signal cityActivated()

    spacing: Kirigami.Units.smallSpacing

    CitySearchField {
        Layout.fillWidth: true
        controller: root.controller
        onLocationAdded: root.cityActivated()
    }

    PlasmaComponents.Button {
        Layout.fillWidth: true
        text: root.controller.detectingLocation ? "Detecting Location..." : "Detect My Location"
        icon.name: "mark-location"
        enabled: !root.controller.detectingLocation
        onClicked: root.controller.detectCurrentLocation()
    }

    PlasmaComponents.Label {
        visible: root.controller.detectLocationError !== ""
        Layout.fillWidth: true
        text: root.controller.detectLocationError
        color: Kirigami.Theme.negativeTextColor
        font.pointSize: Kirigami.Theme.smallFont.pointSize
        wrapMode: Text.WordWrap
    }

    PlasmaComponents.Label {
        text: "Saved Cities"
        font.bold: true
        Layout.topMargin: 4
    }

    ListView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        spacing: 4
        model: root.controller.savedLocations

        delegate: Rectangle {
            required property int index
            required property string displayName
            required property bool isActive
            required property bool hasWeather
            required property string tempShort
            required property string conditionText
            required property string iconName
            required property string localTimeText

            width: ListView.view.width
            height: 52
            radius: 8
            color: isActive
                ? Qt.alpha(Kirigami.Theme.highlightColor, 0.22)
                : ThemeTokens.cardFill(0.6)
            border.color: isActive
                ? Kirigami.Theme.highlightColor
                : ThemeTokens.subtleBorder(0.08)

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 6
                spacing: 6

                MouseArea {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        root.controller.selectLocation(index)
                        root.cityActivated()
                    }

                    RowLayout {
                        anchors.fill: parent
                        spacing: 8
                        Kirigami.Icon {
                            source: hasWeather ? iconName : (isActive ? "emblem-favorite" : "mark-location")
                            implicitWidth: 22
                            implicitHeight: 22
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            PlasmaComponents.Label {
                                Layout.fillWidth: true
                                text: displayName
                                font.bold: isActive
                                elide: Text.ElideRight
                            }
                            PlasmaComponents.Label {
                                Layout.fillWidth: true
                                text: localTimeText + (hasWeather && conditionText !== "" ? ("  •  " + conditionText) : "")
                                font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                                opacity: 0.7
                                elide: Text.ElideRight
                            }
                        }
                        PlasmaComponents.Label {
                            visible: hasWeather && tempShort !== ""
                            text: tempShort
                            font.bold: true
                            font.pointSize: Math.round(Kirigami.Theme.defaultFont.pointSize * 1.15)
                        }
                    }
                }

                PlasmaComponents.ToolButton {
                    visible: root.controller.savedLocations.count > 1
                    icon.name: "arrow-up"
                    enabled: index > 0
                    onClicked: root.controller.moveLocation(index, index - 1)
                    PlasmaComponents.ToolTip.delay: Kirigami.Units.toolTipDelay
                    PlasmaComponents.ToolTip.visible: hovered && !pressed
                    PlasmaComponents.ToolTip.text: "Move up"
                }

                PlasmaComponents.ToolButton {
                    visible: root.controller.savedLocations.count > 1
                    icon.name: "arrow-down"
                    enabled: index < root.controller.savedLocations.count - 1
                    onClicked: root.controller.moveLocation(index, index + 1)
                    PlasmaComponents.ToolTip.delay: Kirigami.Units.toolTipDelay
                    PlasmaComponents.ToolTip.visible: hovered && !pressed
                    PlasmaComponents.ToolTip.text: "Move down"
                }

                PlasmaComponents.ToolButton {
                    icon.name: "edit-delete"
                    enabled: root.controller.savedLocations.count > 1
                    onClicked: root.controller.removeLocation(index)
                    PlasmaComponents.ToolTip.delay: Kirigami.Units.toolTipDelay
                    PlasmaComponents.ToolTip.visible: hovered && !pressed
                    PlasmaComponents.ToolTip.text: "Remove city"
                }
            }
        }
    }
}
