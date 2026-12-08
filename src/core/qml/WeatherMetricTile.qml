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

    radius: 10
    color: Qt.alpha(Kirigami.Theme.alternateBackgroundColor, 0.72)
    border.color: Qt.alpha(Kirigami.Theme.textColor, 0.1)
    implicitHeight: contentCol.implicitHeight + Kirigami.Units.largeSpacing * 2
    implicitWidth: 140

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
                implicitWidth: 16
                implicitHeight: 16
                opacity: 0.75
            }

            QQC2.Label {
                Layout.fillWidth: true
                text: root.title
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                opacity: 0.72
                elide: Text.ElideRight
            }
        }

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
}
