import QtQuick
import org.kde.kirigami as Kirigami

Item {
    id: root

    property real fraction: 0.0
    property bool valid: true
    property var stops: [
        { pos: 0.0, color: "#22c55e" },
        { pos: 0.35, color: "#eab308" },
        { pos: 0.65, color: "#f97316" },
        { pos: 1.0, color: "#ef4444" }
    ]

    implicitHeight: 10
    anchors.left: parent ? parent.left : undefined
    anchors.right: parent ? parent.right : undefined

    onFractionChanged: barCanvas.requestPaint()
    onValidChanged: barCanvas.requestPaint()
    onStopsChanged: barCanvas.requestPaint()

    Canvas {
        id: barCanvas
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            const w = width
            const h = height
            if (w <= 6 || h <= 0) return
            ctx.clearRect(0, 0, w, h)

            const trackH = 5
            const y0 = (h - trackH) * 0.5
            const r = trackH * 0.5

            const grad = ctx.createLinearGradient(0, 0, w, 0)
            const list = root.stops || []
            for (let i = 0; i < list.length; ++i) {
                grad.addColorStop(Math.max(0, Math.min(1, Number(list[i].pos))), String(list[i].color))
            }

            ctx.beginPath()
            ctx.moveTo(r, y0)
            ctx.lineTo(w - r, y0)
            ctx.quadraticCurveTo(w, y0, w, y0 + r)
            ctx.quadraticCurveTo(w, y0 + trackH, w - r, y0 + trackH)
            ctx.lineTo(r, y0 + trackH)
            ctx.quadraticCurveTo(0, y0 + trackH, 0, y0 + r)
            ctx.quadraticCurveTo(0, y0, r, y0)
            ctx.closePath()
            ctx.globalAlpha = root.valid ? 0.85 : 0.28
            ctx.fillStyle = grad
            ctx.fill()
            ctx.globalAlpha = 1.0

            if (root.valid) {
                const f = Math.max(0, Math.min(1, root.fraction))
                const dx = 4.5 + f * (w - 9)
                const dy = h * 0.5
                ctx.beginPath()
                ctx.arc(dx, dy, 4.2, 0, Math.PI * 2)
                ctx.fillStyle = "#ffffff"
                ctx.fill()
                ctx.lineWidth = 1.6
                ctx.strokeStyle = Kirigami.Theme.backgroundColor
                ctx.stroke()
            }
        }
    }
}
