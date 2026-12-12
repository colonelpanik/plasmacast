import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

SurfaceCard {
    id: root

    required property WeatherController controller
    property bool expanded: false
    signal openAqiMapRequested()
    signal closeRequested()

    readonly property var aq: controller ? controller.airQualityDetails : null
    readonly property bool isOpen: expanded && Boolean(aq && aq.valid)

    clip: true
    visible: isOpen || implicitHeight > 1
    opacity: isOpen ? 1.0 : 0.0
    border.color: Qt.alpha(Kirigami.Theme.highlightColor, 0.3)
    implicitHeight: isOpen ? (aqiDrawerCol.implicitHeight + Kirigami.Units.largeSpacing * 2) : 0

    Behavior on implicitHeight {
        NumberAnimation {
            duration: ThemeTokens.animDuration(240)
            easing.type: Easing.OutCubic
        }
    }
    Behavior on opacity {
        NumberAnimation { duration: ThemeTokens.animDuration(180) }
    }

    ColumnLayout {
        id: aqiDrawerCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.smallSpacing

        RowLayout {
            Layout.fillWidth: true
            Kirigami.Heading {
                level: 4
                text: "Air Quality & Pollen Breakdown — " + (root.aq && root.aq.category ? root.aq.category : "")
            }
            Item { Layout.fillWidth: true }
            QQC2.Button {
                text: "Open Live AQI Map"
                icon.name: "globe"
                onClicked: root.openAqiMapRequested()
            }
            QQC2.ToolButton {
                icon.name: "window-close"
                onClicked: root.closeRequested()
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: root.width > 700 ? 6 : 3
            columnSpacing: 12
            rowSpacing: 6

            Repeater {
                model: root.aq ? [
                    { label: "EU AQI", value: (root.aq.euAqi >= 0 ? String(root.aq.euAqi) : "—") },
                    { label: "PM2.5", value: Number(root.aq.pm25 || 0).toFixed(1) + " µg/m³" },
                    { label: "PM10", value: Number(root.aq.pm10 || 0).toFixed(1) + " µg/m³" },
                    { label: "Ozone (O₃)", value: Number(root.aq.ozone || 0).toFixed(0) + " µg/m³" },
                    { label: "NO₂", value: Number(root.aq.no2 || 0).toFixed(1) + " µg/m³" },
                    { label: "SO₂", value: Number(root.aq.so2 || 0).toFixed(1) + " µg/m³" }
                ] : []
                delegate: ColumnLayout {
                    required property var modelData
                    QQC2.Label { text: modelData.label; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                    QQC2.Label { text: modelData.value; font.bold: true }
                }
            }
        }

        Kirigami.Separator {
            visible: Boolean(root.aq && root.aq.hasPollen)
            Layout.fillWidth: true
        }

        GridLayout {
            visible: Boolean(root.aq && root.aq.hasPollen)
            Layout.fillWidth: true
            columns: root.width > 700 ? 6 : 3
            columnSpacing: 12
            rowSpacing: 6

            Repeater {
                model: root.aq ? [
                    { label: "Birch Pollen", val: root.aq.birch },
                    { label: "Grass Pollen", val: root.aq.grass },
                    { label: "Alder Pollen", val: root.aq.alder },
                    { label: "Mugwort", val: root.aq.mugwort },
                    { label: "Olive Pollen", val: root.aq.olive },
                    { label: "Ragweed", val: root.aq.ragweed }
                ] : []
                delegate: ColumnLayout {
                    required property var modelData
                    visible: (modelData.val !== undefined ? modelData.val : -1) >= 0
                    QQC2.Label { text: modelData.label; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                    QQC2.Label { text: Number(modelData.val || 0).toFixed(0) + " gr/m³"; font.bold: true }
                }
            }
        }
    }
}
