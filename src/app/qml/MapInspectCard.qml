import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

Rectangle {
    id: root

    required property WeatherController controller
    signal dismissRequested()

    readonly property var pt: controller ? controller.inspectedPoint : ({})

    visible: Boolean(pt) && (pt.loading === true || pt.valid === true || Boolean(pt.error && pt.error.length > 0))
    radius: ThemeTokens.radiusMd
    color: ThemeTokens.floatingFill(0.94)
    border.color: Qt.alpha(ThemeTokens.pinInspect, 0.55)
    border.width: 1.5
    width: 272
    implicitHeight: inspectCol.implicitHeight + 18

    ColumnLayout {
        id: inspectCol
        anchors.fill: parent
        anchors.margins: 10
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Kirigami.Icon {
                source: "mark-location"
                color: ThemeTokens.pinInspect
                implicitWidth: 16
                implicitHeight: 16
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                QQC2.Label {
                    text: root.pt.placeName || root.pt.coordLabel || ""
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                QQC2.Label {
                    text: root.pt.coordLabel || ""
                    visible: Boolean(root.pt.placeName && root.pt.placeName !== root.pt.coordLabel)
                    font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                    opacity: 0.7
                }
            }

            QQC2.ToolButton {
                icon.name: "window-close"
                display: QQC2.AbstractButton.IconOnly
                implicitWidth: 24
                implicitHeight: 24
                padding: 0
                onClicked: root.dismissRequested()
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.text: "Dismiss pin"
            }
        }

        RowLayout {
            visible: root.pt.loading === true
            Layout.fillWidth: true
            spacing: 8
            QQC2.BusyIndicator {
                running: root.pt.loading === true
                implicitWidth: 18
                implicitHeight: 18
            }
            QQC2.Label {
                text: "Reading live weather..."
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                opacity: 0.8
            }
        }

        QQC2.Label {
            visible: !root.pt.loading && Boolean(root.pt.error && root.pt.error.length > 0)
            text: root.pt.error || ""
            color: Kirigami.Theme.negativeTextColor
            font.pointSize: Kirigami.Theme.smallFont.pointSize
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        RowLayout {
            visible: root.pt.valid === true
            Layout.fillWidth: true
            spacing: 10

            Kirigami.Icon {
                source: root.pt.iconName || "weather-clear"
                implicitWidth: 34
                implicitHeight: 34
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                QQC2.Label {
                    text: root.pt.tempText || ""
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.45
                    font.bold: true
                }
                QQC2.Label {
                    text: root.pt.conditionText || ""
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                    opacity: 0.85
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }

        GridLayout {
            visible: root.pt.valid === true
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 10
            rowSpacing: 3

            QQC2.Label { text: "Wind: " + (root.pt.windText || "—"); font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.85 }
            QQC2.Label { text: "Humidity: " + (root.pt.humidityText || "—"); font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.85 }
            QQC2.Label { text: "Pressure: " + (root.pt.pressureText || "—"); font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.85 }
            QQC2.Label { text: "Precip: " + (root.pt.precipText || "—"); font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.85 }
        }

        QQC2.Button {
            visible: root.pt.valid === true
            Layout.fillWidth: true
            text: "Save as City"
            icon.name: "list-add"
            onClicked: {
                if (root.controller) {
                    root.controller.saveInspectedPointAsCity()
                }
                root.dismissRequested()
            }
        }
    }
}
