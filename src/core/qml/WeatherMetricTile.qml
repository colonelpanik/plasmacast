import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Rectangle {
    id: root

    property string title: ""
    property string value: ""
    property string subtitle: ""
    property string iconName: ""
    property bool clickable: false
    property alias trailingVisual: trailingSlot.data
    property alias footerVisual: footerSlot.data
    signal clicked()

    readonly property bool hovered: clickable && clickArea.containsMouse

    radius: ThemeTokens.radiusMd
    color: hovered ? ThemeTokens.cardFill(0.92) : ThemeTokens.cardFill(0.72)
    border.color: hovered
        ? Qt.alpha(Kirigami.Theme.highlightColor, 0.55)
        : ThemeTokens.subtleBorder(0.10)
    implicitHeight: contentCol.implicitHeight + Kirigami.Units.largeSpacing * 2
    implicitWidth: 140

    Behavior on color { ColorAnimation { duration: ThemeTokens.animDuration(140) } }
    Behavior on border.color { ColorAnimation { duration: ThemeTokens.animDuration(140) } }

    ColumnLayout {
        id: contentCol
        anchors.fill: parent
        anchors.margins: Kirigami.Units.largeSpacing
        spacing: 4

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Kirigami.Icon {
                visible: root.iconName !== ""
                source: root.iconName
                isMask: root.iconName.startsWith("qrc:/")
                color: Kirigami.Theme.textColor
                implicitWidth: 16
                implicitHeight: 16
                opacity: 0.78
            }

            QQC2.Label {
                Layout.fillWidth: true
                text: root.title
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                opacity: 0.72
                elide: Text.ElideRight
            }

            Kirigami.Icon {
                visible: root.clickable
                source: "go-next"
                implicitWidth: 13
                implicitHeight: 13
                opacity: root.hovered ? 0.95 : 0.42
                Behavior on opacity { NumberAnimation { duration: ThemeTokens.animDuration(140) } }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3

                QQC2.Label {
                    Layout.fillWidth: true
                    text: root.value
                    font.pointSize: Math.round(Kirigami.Theme.defaultFont.pointSize * 1.35)
                    font.bold: true
                    elide: Text.ElideRight
                }

                QQC2.Label {
                    visible: root.subtitle !== ""
                    Layout.fillWidth: true
                    text: root.subtitle
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                    opacity: 0.65
                    elide: Text.ElideRight
                }
            }

            Item {
                id: trailingSlot
                visible: children.length > 0
                Layout.alignment: Qt.AlignVCenter
                implicitWidth: children.length > 0 ? children[0].implicitWidth : 0
                implicitHeight: children.length > 0 ? children[0].implicitHeight : 0
            }
        }

        Item {
            id: footerSlot
            visible: children.length > 0
            Layout.fillWidth: true
            Layout.topMargin: 2
            implicitHeight: children.length > 0 ? children[0].implicitHeight : 0
        }
    }

    MouseArea {
        id: clickArea
        anchors.fill: parent
        enabled: root.clickable
        hoverEnabled: root.clickable
        cursorShape: root.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.clicked()
    }
}
