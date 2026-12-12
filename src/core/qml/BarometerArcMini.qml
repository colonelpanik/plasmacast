import QtQuick
import org.kde.kirigami as Kirigami

Item {
    id: root

    property real pressureHpa: 1013.2
    property string trendLabel: ""
    implicitWidth: 38
    implicitHeight: 26

    readonly property real norm: Math.max(0, Math.min(1, (pressureHpa - 970.0) / 75.0))
    readonly property color accentColor: {
        if (trendLabel.indexOf("↑") >= 0) return "#4ade80"
        if (trendLabel.indexOf("↓") >= 0) return "#f97316"
        return Kirigami.Theme.highlightColor
    }

    onNormChanged: arcCanvas.requestPaint()
    onAccentColorChanged: arcCanvas.requestPaint()

    Canvas {
        id: arcCanvas
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            const w = width
            const h = height
            const cx = w * 0.5
            const cy = h - 4
            const r = Math.min(w * 0.5 - 3, h - 7)
            ctx.clearRect(0, 0, w, h)

            const startA = Math.PI * 1.12
            const endA = Math.PI * 1.88
            const needleA = startA + (endA - startA) * root.norm

            // Background arc
            ctx.strokeStyle = Qt.alpha(Kirigami.Theme.textColor, 0.2)
            ctx.lineWidth = 3
            ctx.lineCap = "round"
            ctx.beginPath()
            ctx.arc(cx, cy, r, startA, endA)
            ctx.stroke()

            // Active fill arc
            ctx.strokeStyle = Qt.alpha(root.accentColor, 0.78)
            ctx.beginPath()
            ctx.arc(cx, cy, r, startA, needleA)
            ctx.stroke()

            // Needle
            ctx.strokeStyle = Kirigami.Theme.textColor
            ctx.lineWidth = 1.6
            ctx.beginPath()
            ctx.moveTo(cx, cy)
            ctx.lineTo(cx + Math.cos(needleA) * (r - 1.5), cy + Math.sin(needleA) * (r - 1.5))
            ctx.stroke()

            ctx.fillStyle = root.accentColor
            ctx.beginPath()
            ctx.arc(cx, cy, 2.3, 0, Math.PI * 2)
            ctx.fill()
        }
    }
}
