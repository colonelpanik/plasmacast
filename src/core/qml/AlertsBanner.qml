import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

Rectangle {
    id: root

    required property WeatherController controller
    property bool compact: false
    property bool expanded: false
    signal openFullAppRequested()

    readonly property var primaryAlert: controller && controller.activeAlerts.length > 0
        ? controller.activeAlerts[0] : ({})
    readonly property bool isHighSeverity: {
        const sev = primaryAlert && primaryAlert.severity ? String(primaryAlert.severity) : ""
        return sev === "Extreme" || sev === "Severe"
    }
    readonly property color accentColor: isHighSeverity ? ThemeTokens.alertSevere : ThemeTokens.alertModerate

    visible: controller && controller.alertCount > 0
    clip: true
    radius: compact ? 8 : ThemeTokens.radiusLg
    color: Qt.alpha(accentColor, compact ? 0.18 : 0.16)
    border.color: Qt.alpha(accentColor, 0.55)
    border.width: compact ? 1 : 1.5
    implicitHeight: headerWrap.implicitHeight
        + (root.expanded ? (detailsWrap.implicitHeight + (compact ? 6 : 8)) : 0)
        + (compact ? 12 : 20)

    Behavior on implicitHeight {
        NumberAnimation {
            duration: ThemeTokens.animDuration(220)
            easing.type: Easing.OutCubic
        }
    }

    ColumnLayout {
        id: alertsCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: root.compact ? 6 : 10
        spacing: root.compact ? 6 : 8

        Item {
            id: headerWrap
            Layout.fillWidth: true
            implicitHeight: headerRow.implicitHeight

            RowLayout {
                id: headerRow
                anchors.fill: parent
                spacing: root.compact ? 6 : 10

                Kirigami.Icon {
                    source: "dialog-warning"
                    color: root.accentColor
                    implicitWidth: root.compact ? 16 : 22
                    implicitHeight: root.compact ? 16 : 22
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1

                    QQC2.Label {
                        Layout.fillWidth: true
                        text: {
                            const ev = root.primaryAlert.event || "Weather Advisory"
                            if (root.controller.alertCount > 1) {
                                return root.compact
                                    ? (ev + " (+" + (root.controller.alertCount - 1) + ")")
                                    : (ev + "  (+" + (root.controller.alertCount - 1) + " more)")
                            }
                            return ev
                        }
                        font.bold: true
                        font.pointSize: root.compact ? Kirigami.Theme.smallFont.pointSize : Kirigami.Theme.defaultFont.pointSize
                        elide: Text.ElideRight
                    }

                    QQC2.Label {
                        visible: Boolean(root.primaryAlert.area || root.primaryAlert.expiresLabel || (!root.compact && root.primaryAlert.source))
                        Layout.fillWidth: true
                        text: {
                            const parts = []
                            if (root.primaryAlert.area) parts.push(root.primaryAlert.area)
                            if (root.primaryAlert.expiresLabel) parts.push("Until " + root.primaryAlert.expiresLabel)
                            if (!root.compact && root.primaryAlert.source) parts.push(root.primaryAlert.source)
                            return parts.join(root.compact ? " • " : "  •  ")
                        }
                        font.pointSize: root.compact
                            ? Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                            : Kirigami.Theme.smallFont.pointSize
                        opacity: 0.8
                        elide: Text.ElideRight
                    }
                }

                QQC2.ToolButton {
                    visible: !root.compact
                    text: root.expanded ? "Hide Details" : "Details"
                    icon.name: root.expanded ? "arrow-up" : "arrow-down"
                    onClicked: root.expanded = !root.expanded
                }

                Kirigami.Icon {
                    visible: root.compact
                    source: "arrow-down"
                    implicitWidth: 14
                    implicitHeight: 14
                    opacity: 0.75
                    rotation: root.expanded ? 180 : 0
                    Behavior on rotation {
                        NumberAnimation {
                            duration: ThemeTokens.animDuration(200)
                            easing.type: Easing.OutCubic
                        }
                    }
                }
            }

            MouseArea {
                visible: root.compact
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.expanded = !root.expanded
            }
        }

        ColumnLayout {
            id: detailsWrap
            visible: root.expanded || opacity > 0.01
            opacity: root.expanded ? 1.0 : 0.0
            Layout.fillWidth: true
            spacing: root.compact ? 6 : 8
            Behavior on opacity {
                NumberAnimation { duration: ThemeTokens.animDuration(180) }
            }

            Repeater {
                model: root.controller ? root.controller.activeAlerts : []
                delegate: Rectangle {
                    required property var modelData
                    Layout.fillWidth: true
                    radius: root.compact ? 6 : 8
                    color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.55)
                    border.color: ThemeTokens.subtleBorder(0.12)
                    implicitHeight: itemCol.implicitHeight + (root.compact ? 10 : 14)

                    ColumnLayout {
                        id: itemCol
                        anchors.fill: parent
                        anchors.margins: root.compact ? 6 : 8
                        spacing: root.compact ? 2 : 3

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            QQC2.Label {
                                Layout.fillWidth: true
                                text: modelData.headline || modelData.event || "Weather Alert"
                                font.bold: true
                                font.pointSize: root.compact ? Kirigami.Theme.smallFont.pointSize : Kirigami.Theme.defaultFont.pointSize
                                wrapMode: Text.WordWrap
                            }
                            Rectangle {
                                visible: !root.compact
                                radius: 4
                                color: Qt.alpha((modelData.severity === "Extreme" || modelData.severity === "Severe")
                                    ? ThemeTokens.alertSevere : ThemeTokens.alertModerate, 0.22)
                                implicitWidth: sevLbl.implicitWidth + 10
                                implicitHeight: sevLbl.implicitHeight + 4
                                QQC2.Label {
                                    id: sevLbl
                                    anchors.centerIn: parent
                                    text: modelData.severity || "Advisory"
                                    font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                                    font.bold: true
                                }
                            }
                        }

                        QQC2.Label {
                            visible: Boolean(modelData.area || modelData.expiresLabel || modelData.source)
                            Layout.fillWidth: true
                            text: {
                                const parts = []
                                if (modelData.area) parts.push(modelData.area)
                                if (modelData.expiresLabel) parts.push("Expires " + modelData.expiresLabel)
                                if (modelData.source) parts.push(modelData.source)
                                return parts.join(root.compact ? " • " : "  •  ")
                            }
                            font.pointSize: root.compact
                                ? Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                                : Kirigami.Theme.smallFont.pointSize
                            opacity: 0.72
                            wrapMode: Text.WordWrap
                        }

                        QQC2.Label {
                            visible: Boolean(modelData.description && modelData.description.length > 0)
                            Layout.fillWidth: true
                            text: modelData.description || ""
                            font.pointSize: root.compact
                                ? Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                                : Kirigami.Theme.smallFont.pointSize
                            wrapMode: Text.WordWrap
                            opacity: 0.88
                        }
                    }
                }
            }

            QQC2.Button {
                visible: root.compact
                Layout.alignment: Qt.AlignRight
                text: "Open Full App"
                icon.name: "window-new"
                onClicked: root.openFullAppRequested()
            }
        }
    }
}
