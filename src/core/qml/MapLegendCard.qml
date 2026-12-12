import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

Rectangle {
    id: root

    required property WeatherController controller
    property string layerId: "radar"
    property bool compact: false
    property bool showGridLoading: false
    property string gridLoadingText: ""
    property string footerText: ""

    readonly property var spec: {
        // Bind to radar source, active location, and imperial unit setting so legends update live
        const _src = controller && controller.radarModel ? controller.radarModel.activeSource : ""
        const _loc = controller ? controller.activeLocation : null
        const _imp = controller && controller.settings ? controller.settings.isImperial : false
        return controller ? controller.legendSpecForLayer(root.layerId) : ({})
    }
    readonly property string legendType: spec && spec.type ? spec.type : "gradient"
    readonly property var stops: spec && spec.stops ? spec.stops : []
    readonly property var ticks: spec && spec.ticks ? spec.ticks : []
    readonly property var swatches: spec && spec.swatches ? spec.swatches : []

    onSpecChanged: gradientCanvas.requestPaint()

    radius: compact ? ThemeTokens.radiusSm : ThemeTokens.radiusMd
    color: ThemeTokens.floatingFill(compact ? 0.85 : 0.92)
    border.color: ThemeTokens.subtleBorder(compact ? 0.14 : 0.16)
    implicitWidth: compact
        ? (legendCol.implicitWidth + 14)
        : Math.max(230, legendCol.implicitWidth + 20)
    implicitHeight: legendCol.implicitHeight + (compact ? 10 : 16)
    clip: true

    ColumnLayout {
        id: legendCol
        anchors.fill: parent
        anchors.margins: root.compact ? 5 : 10
        anchors.leftMargin: root.compact ? 7 : 10
        anchors.rightMargin: root.compact ? 7 : 10
        spacing: root.compact ? 3 : 5

        // Full mode header: Title + Unit
        RowLayout {
            visible: !root.compact
            Layout.fillWidth: true
            spacing: 6

            QQC2.Label {
                text: root.spec && root.spec.title ? root.spec.title : ""
                font.bold: true
                font.pointSize: Kirigami.Theme.smallFont.pointSize
            }
            Item { Layout.fillWidth: true }
            QQC2.Label {
                text: root.spec && root.spec.unit ? root.spec.unit : ""
                font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                opacity: 0.7
            }
        }

        // Gradient bar (compact: [min] [bar] [max]; full: full-width bar)
        RowLayout {
            visible: root.legendType === "gradient"
            Layout.fillWidth: true
            spacing: 6

            QQC2.Label {
                visible: root.compact && Boolean(root.spec && root.spec.compactMin)
                text: root.spec && root.spec.compactMin ? root.spec.compactMin : ""
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                opacity: 0.8
            }

            Item {
                Layout.fillWidth: !root.compact
                Layout.preferredWidth: root.compact ? 92 : 210
                Layout.preferredHeight: root.compact ? 6 : 10

                Canvas {
                    id: gradientCanvas
                    anchors.fill: parent
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()
                    onPaint: {
                        const ctx = getContext("2d")
                        const w = width
                        const h = height
                        if (w <= 0 || h <= 0) return
                        ctx.clearRect(0, 0, w, h)

                        const list = root.stops
                        if (!list || list.length === 0) return
                        const grad = ctx.createLinearGradient(0, 0, w, 0)
                        for (let i = 0; i < list.length; ++i) {
                            grad.addColorStop(Math.max(0, Math.min(1, Number(list[i].pos))), String(list[i].color))
                        }

                        const r = h * 0.5
                        ctx.beginPath()
                        ctx.moveTo(r, 0)
                        ctx.lineTo(w - r, 0)
                        ctx.quadraticCurveTo(w, 0, w, r)
                        ctx.quadraticCurveTo(w, h, w - r, h)
                        ctx.lineTo(r, h)
                        ctx.quadraticCurveTo(0, h, 0, r)
                        ctx.quadraticCurveTo(0, 0, r, 0)
                        ctx.closePath()
                        ctx.fillStyle = grad
                        ctx.fill()

                        if (root.spec && root.spec.bordered) {
                            ctx.strokeStyle = Qt.alpha(Kirigami.Theme.textColor, 0.22)
                            ctx.lineWidth = 1
                            ctx.stroke()
                        }
                    }
                }
            }

            QQC2.Label {
                visible: root.compact && Boolean(root.spec && root.spec.compactMax)
                text: root.spec && root.spec.compactMax ? root.spec.compactMax : ""
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                opacity: 0.8
            }
        }

        // Categorical swatch chips (e.g. NWS Alerts, MTG Dust RGB)
        RowLayout {
            visible: root.legendType === "swatches"
            Layout.fillWidth: true
            spacing: 4

            Repeater {
                model: root.swatches
                delegate: Rectangle {
                    required property string modelData
                    Layout.fillWidth: !root.compact
                    Layout.preferredWidth: root.compact ? 20 : 40
                    Layout.preferredHeight: root.compact ? 6 : 10
                    radius: root.compact ? 3 : 4
                    color: modelData
                }
            }

            QQC2.Label {
                visible: root.compact && Boolean(root.spec && root.spec.unit)
                text: root.spec && root.spec.unit ? root.spec.unit : ""
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                opacity: 0.85
            }
        }

        // Outline legend (e.g. Storm Cells RDT)
        RowLayout {
            visible: root.legendType === "outline"
            Layout.fillWidth: true
            spacing: 8

            Rectangle {
                Layout.preferredWidth: root.compact ? 18 : 26
                Layout.preferredHeight: root.compact ? 10 : 12
                radius: 3
                color: "transparent"
                border.color: root.spec && root.spec.outlineColor ? root.spec.outlineColor : "#ff0000"
                border.width: 2.5
            }

            QQC2.Label {
                text: root.compact
                    ? (root.spec && root.spec.title ? root.spec.title : "Storm Cells")
                    : (root.spec && root.spec.outlineLabel ? root.spec.outlineLabel : "")
                font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                opacity: 0.85
            }
        }

        // Scale ticks row (full mode only)
        RowLayout {
            visible: !root.compact && root.ticks.length > 0
            Layout.fillWidth: true
            spacing: 4

            Repeater {
                id: tickRepeater
                model: root.ticks
                delegate: QQC2.Label {
                    required property int index
                    required property string modelData
                    Layout.fillWidth: true
                    horizontalAlignment: index === 0 ? Text.AlignLeft
                        : (index === tickRepeater.count - 1 ? Text.AlignRight : Text.AlignHCenter)
                    text: modelData
                    font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                    opacity: 0.8
                }
            }
        }

        // Optional grid loading status row
        RowLayout {
            visible: root.showGridLoading
            Layout.fillWidth: true
            spacing: 6
            QQC2.BusyIndicator {
                running: visible
                Layout.preferredWidth: 14
                Layout.preferredHeight: 14
            }
            QQC2.Label {
                text: root.gridLoadingText
                font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                opacity: 0.75
            }
        }

        // Optional compact footer attribution line
        QQC2.Label {
            visible: root.footerText !== ""
            Layout.fillWidth: true
            text: root.footerText
            font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
            opacity: 0.65
            elide: Text.ElideRight
        }
    }
}
