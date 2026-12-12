import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

SurfaceCard {
    id: root

    required property WeatherController controller
    property bool expanded: false
    signal closeRequested()

    readonly property var astro: controller ? controller.astronomyDetails : null
    readonly property bool isOpen: expanded && Boolean(astro)

    clip: true
    visible: isOpen || implicitHeight > 1
    opacity: isOpen ? 1.0 : 0.0
    border.color: Qt.alpha(ThemeTokens.goldenHourAm, 0.35)
    implicitHeight: isOpen ? (astroDrawerCol.implicitHeight + Kirigami.Units.largeSpacing * 2) : 0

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
        id: astroDrawerCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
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
                onClicked: root.closeRequested()
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: root.width > 740 ? 5 : 2
            columnSpacing: 14
            rowSpacing: 8

            ColumnLayout {
                spacing: 1
                QQC2.Label { text: "Daylight"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                QQC2.Label { text: root.astro ? (root.astro.daylightDuration || "--") : "--"; font.bold: true }
                QQC2.Label {
                    visible: Boolean(root.astro && root.astro.daylightDelta)
                    text: root.astro ? (root.astro.daylightDelta || "") : ""
                    font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                    opacity: 0.7
                }
            }
            ColumnLayout {
                spacing: 1
                QQC2.Label { text: "Morning Golden Hour"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                QQC2.Label { text: root.astro ? (root.astro.goldenHourAm || "--") : "--"; font.bold: true; color: ThemeTokens.goldenHourAm }
                QQC2.Label {
                    text: "Civil dawn " + (root.astro && root.astro.civilDawn ? root.astro.civilDawn : "--:--")
                    font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                    opacity: 0.7
                }
            }
            ColumnLayout {
                spacing: 1
                QQC2.Label { text: "Evening Golden Hour"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                QQC2.Label { text: root.astro ? (root.astro.goldenHourPm || "--") : "--"; font.bold: true; color: ThemeTokens.goldenHourPm }
                QQC2.Label {
                    text: "Civil dusk " + (root.astro && root.astro.civilDusk ? root.astro.civilDusk : "--:--")
                    font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                    opacity: 0.7
                }
            }
            ColumnLayout {
                spacing: 1
                QQC2.Label { text: "Lunar Phase"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                QQC2.Label {
                    text: root.astro ? ((root.astro.moonGlyph || "") + " " + (root.astro.moonName || "")) : ""
                    font.bold: true
                }
                QQC2.Label {
                    text: (root.astro && root.astro.moonIllumination !== undefined ? root.astro.moonIllumination : 0) + "% illuminated"
                    font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                    opacity: 0.7
                }
            }
            ColumnLayout {
                spacing: 1
                QQC2.Label { text: "Stargazing Tonight"; font.pointSize: Kirigami.Theme.smallFont.pointSize; opacity: 0.65 }
                QQC2.Label {
                    text: root.astro ? (root.astro.stargazingSummary || "--") : "--"
                    font.bold: true
                    color: (root.astro && (root.astro.stargazingStars || 0) >= 4) ? ThemeTokens.stargazingGood : Kirigami.Theme.textColor
                }
                QQC2.Label {
                    text: (root.astro && root.astro.nightCloudCover !== undefined ? root.astro.nightCloudCover : 0) + "% night clouds"
                    font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                    opacity: 0.7
                }
            }
        }
    }
}
