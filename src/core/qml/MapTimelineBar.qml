import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

Rectangle {
    id: root

    property bool compact: false
    property int frameCount: 0
    property int currentIndex: 0
    property bool playing: false
    property string speedLabel: "1×"
    property string timestampText: "--:--"
    property color timestampFill: Qt.alpha(Kirigami.Theme.highlightColor, 0.18)
    property color timestampBorder: "transparent"
    property string attributionText: ""
    property double opacityValue: 0.76
    property double opacityMin: 0.2
    property bool showRefreshButton: true
    property bool showFutureToggle: false
    property bool futureChecked: false
    property bool showForecastGuide: false
    property real nowFraction: 1.0
    property color futureGuideColor: Qt.alpha(ThemeTokens.forecastModel, 0.65)
    default property alias footerContent: extraFooterSlot.data

    signal stepBackwardRequested()
    signal togglePlayRequested()
    signal stepForwardRequested()
    signal cycleSpeedRequested()
    signal frameScrubbed(int index)
    signal refreshRequested()
    signal futureToggled(bool checked)
    signal opacityScrubbed(double value)

    radius: ThemeTokens.radiusMd
    color: ThemeTokens.floatingFill(0.92)
    border.color: ThemeTokens.subtleBorder(0.16)
    implicitHeight: barLayout.implicitHeight + (compact ? 10 : 16)

    ColumnLayout {
        id: barLayout
        anchors.fill: parent
        anchors.margins: root.compact ? 6 : 10
        spacing: root.compact ? 4 : 6

        RowLayout {
            Layout.fillWidth: true
            spacing: 4

            QQC2.ToolButton {
                icon.name: "media-skip-backward"
                enabled: root.frameCount > 1
                onClicked: root.stepBackwardRequested()
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                QQC2.ToolTip.visible: hovered && !pressed
                QQC2.ToolTip.text: "Previous frame"
            }

            QQC2.ToolButton {
                icon.name: root.playing ? "media-playback-pause" : "media-playback-start"
                enabled: root.frameCount > 1
                onClicked: root.togglePlayRequested()
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                QQC2.ToolTip.visible: hovered && !pressed
                QQC2.ToolTip.text: root.playing ? "Pause animation" : "Play animation"
            }

            QQC2.ToolButton {
                icon.name: "media-skip-forward"
                enabled: root.frameCount > 1
                onClicked: root.stepForwardRequested()
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                QQC2.ToolTip.visible: hovered && !pressed
                QQC2.ToolTip.text: "Next frame"
            }

            QQC2.ToolButton {
                visible: !root.compact
                text: root.speedLabel
                enabled: root.frameCount > 1
                font.bold: true
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                onClicked: root.cycleSpeedRequested()
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                QQC2.ToolTip.visible: hovered && !pressed
                QQC2.ToolTip.text: "Cycle playback speed (0.5× / 1× / 2×)"
            }

            Item {
                Layout.fillWidth: true
                implicitHeight: frameSlider.implicitHeight + (root.showForecastGuide ? 8 : 0)

                Item {
                    visible: root.showForecastGuide && root.frameCount > 1
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    anchors.bottom: parent.bottom
                    height: 6

                    Rectangle {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.max(0, parent.width * root.nowFraction)
                        height: 3
                        radius: 1.5
                        color: Qt.alpha(ThemeTokens.precipRain, 0.55)
                    }
                    Rectangle {
                        anchors.left: parent.left
                        anchors.leftMargin: Math.max(0, parent.width * root.nowFraction)
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        height: 3
                        radius: 1.5
                        color: root.futureGuideColor
                    }
                    Rectangle {
                        x: Math.round(parent.width * root.nowFraction) - 1
                        anchors.verticalCenter: parent.verticalCenter
                        width: 2
                        height: 7
                        radius: 1
                        color: Kirigami.Theme.textColor
                        opacity: 0.75
                    }
                }

                QQC2.Slider {
                    id: frameSlider
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    from: 0
                    to: root.frameCount > 1 ? root.frameCount - 1 : 1
                    stepSize: 1
                    snapMode: QQC2.Slider.SnapAlways
                    enabled: root.frameCount > 1
                    value: root.currentIndex
                    onMoved: root.frameScrubbed(Math.round(value))
                }
            }

            Rectangle {
                radius: 5
                color: root.timestampFill
                border.color: root.timestampBorder
                border.width: root.timestampBorder !== "transparent" ? 1 : 0
                implicitWidth: tsLabel.implicitWidth + 14
                implicitHeight: tsLabel.implicitHeight + 6

                QQC2.Label {
                    id: tsLabel
                    anchors.centerIn: parent
                    text: root.timestampText
                    font.bold: true
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                }
            }

            QQC2.ToolButton {
                visible: root.showFutureToggle
                checkable: true
                checked: root.futureChecked
                text: root.compact ? "+Fut" : "Future"
                font.bold: checked
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                onClicked: root.futureToggled(checked)
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                QQC2.ToolTip.visible: hovered && !pressed
                QQC2.ToolTip.text: "Toggle Future Radar (+10m..+2h: HRRR / DWD RV models or STEPS Radar+NWP blend with 700 hPa steering)"
            }

            QQC2.ToolButton {
                visible: root.showRefreshButton
                icon.name: "view-refresh"
                onClicked: root.refreshRequested()
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                QQC2.ToolTip.visible: hovered && !pressed
                QQC2.ToolTip.text: "Refresh frames"
            }
        }

        // Optional custom footer (e.g. Radar source selector) OR standard attribution + opacity row
        RowLayout {
            id: extraFooterSlot
            visible: children.length > 0
            Layout.fillWidth: true
            spacing: 6
        }

        RowLayout {
            visible: extraFooterSlot.children.length === 0
            Layout.fillWidth: true
            spacing: 10

            QQC2.Label {
                text: root.attributionText
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                opacity: 0.8
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            QQC2.Label {
                visible: !root.compact
                text: "Opacity"
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                opacity: 0.75
            }

            QQC2.Slider {
                visible: !root.compact
                implicitWidth: 90
                from: root.opacityMin
                to: 1.0
                value: root.opacityValue
                onMoved: root.opacityScrubbed(value)
            }
        }
    }
}
