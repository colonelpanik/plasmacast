import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

Kirigami.ScrollablePage {
    id: root

    required property WeatherController controller
    signal citySelected()

    title: "Cities & Location Search"

    ColumnLayout {
        width: parent.width
        spacing: Kirigami.Units.largeSpacing

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: true
            type: Kirigami.MessageType.Information
            text: "City search is powered by Open-Meteo Geocoding (free, worldwide, no API key needed). Saved cities sync automatically with the Plasma 6 panel widget."
        }

        Rectangle {
            Layout.fillWidth: true
            radius: 12
            color: Qt.alpha(Kirigami.Theme.alternateBackgroundColor, 0.65)
            border.color: Qt.alpha(Kirigami.Theme.textColor, 0.1)
            implicitHeight: searchWrap.implicitHeight + Kirigami.Units.largeSpacing * 2

            ColumnLayout {
                id: searchWrap
                anchors.fill: parent
                anchors.margins: Kirigami.Units.largeSpacing
                spacing: Kirigami.Units.smallSpacing

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing

                    Kirigami.Heading {
                        level: 4
                        text: "Find Your City"
                    }

                    Item { Layout.fillWidth: true }

                    QQC2.Button {
                        text: controller.detectingLocation ? "Detecting..." : "Detect My Location"
                        icon.name: "mark-location"
                        enabled: !controller.detectingLocation
                        onClicked: controller.detectCurrentLocation()
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.text: "Detect your approximate city via IP geolocation (keyless, no tracking)"
                    }
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: controller.detectLocationError !== ""
                    type: Kirigami.MessageType.Error
                    text: controller.detectLocationError
                }

                CitySearchField {
                    Layout.fillWidth: true
                    controller: root.controller
                    onLocationAdded: root.citySelected()
                }
            }
        }

        Kirigami.Heading {
            level: 3
            text: "Saved Cities (" + controller.savedLocations.count + ")"
        }

        Repeater {
            model: controller.savedLocations

            delegate: Rectangle {
                required property int index
                required property string name
                required property string displayName
                required property double latitude
                required property double longitude
                required property string timezone
                required property bool isActive

                Layout.fillWidth: true
                implicitHeight: 68
                radius: 10
                color: isActive
                    ? Qt.alpha(Kirigami.Theme.highlightColor, 0.18)
                    : Qt.alpha(Kirigami.Theme.alternateBackgroundColor, 0.65)
                border.color: isActive
                    ? Kirigami.Theme.highlightColor
                    : Qt.alpha(Kirigami.Theme.textColor, 0.1)

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: Kirigami.Units.largeSpacing
                    spacing: Kirigami.Units.largeSpacing

                    Kirigami.Icon {
                        source: isActive ? "emblem-favorite" : "mark-location"
                        implicitWidth: 26
                        implicitHeight: 26
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        QQC2.Label {
                            text: displayName
                            font.bold: true
                            font.pointSize: Math.round(Kirigami.Theme.defaultFont.pointSize * 1.1)
                        }

                        QQC2.Label {
                            text: "Lat " + latitude.toFixed(3) + "°, Lon " + longitude.toFixed(3)
                                + "°  •  Timezone: " + timezone
                            font.pointSize: Kirigami.Theme.smallFont.pointSize
                            opacity: 0.7
                        }
                    }

                    QQC2.Button {
                        text: isActive ? "Active" : "Select"
                        enabled: !isActive
                        icon.name: isActive ? "checkmark" : "go-next"
                        onClicked: {
                            controller.selectLocation(index)
                            root.citySelected()
                        }
                    }

                    QQC2.ToolButton {
                        icon.name: "edit-delete"
                        enabled: controller.savedLocations.count > 1
                        onClicked: controller.removeLocation(index)
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.text: "Remove saved city"
                    }
                }
            }
        }
    }
}
