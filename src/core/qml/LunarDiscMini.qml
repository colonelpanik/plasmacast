import QtQuick
import org.kde.kirigami as Kirigami

Item {
    id: root

    property real phaseFraction: 0.0 // 0=New, 0.25=FirstQ, 0.5=Full, 0.75=LastQ
    implicitWidth: 32
    implicitHeight: 32

    onPhaseFractionChanged: moonCanvas.requestPaint()

    Canvas {
        id: moonCanvas
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            const w = width
            const h = height
            const cx = w * 0.5
            const cy = h * 0.5
            const r = Math.min(w, h) * 0.5 - 2.5
            ctx.clearRect(0, 0, w, h)

            const phase = ((root.phaseFraction % 1.0) + 1.0) % 1.0
            const isDark = Kirigami.Theme.backgroundColor.hslLightness < 0.5
            const litColor = isDark ? "#e2e8f0" : "#f8fafc"
            const darkColor = isDark ? "#232a36" : "#94a3b8"

            // Base dark lunar disc
            ctx.fillStyle = darkColor
            ctx.beginPath()
            ctx.arc(cx, cy, r, 0, Math.PI * 2)
            ctx.fill()

            // Illuminated portion using accurate terminator ellipse
            if (phase > 0.015 && phase < 0.985) {
                ctx.save()
                ctx.beginPath()
                ctx.arc(cx, cy, r, 0, Math.PI * 2)
                ctx.clip()

                const waxing = phase < 0.5
                const k = Math.cos(phase * Math.PI * 2.0) // +1 at new, -1 at full

                ctx.fillStyle = litColor
                ctx.beginPath()
                if (waxing) {
                    ctx.arc(cx, cy, r, -Math.PI * 0.5, Math.PI * 0.5, false)
                } else {
                    ctx.arc(cx, cy, r, Math.PI * 0.5, -Math.PI * 0.5, false)
                }
                ctx.closePath()
                ctx.fill()

                // Terminator ellipse: lit when gibbous (k < 0), dark when crescent (k > 0)
                ctx.fillStyle = k < 0 ? litColor : darkColor
                ctx.beginPath()
                ctx.save()
                ctx.translate(cx, cy)
                ctx.scale(Math.max(0.01, Math.abs(k)), 1.0)
                ctx.arc(0, 0, r, 0, Math.PI * 2)
                ctx.restore()
                ctx.fill()

                ctx.restore()
            }

            // Crisp outer lunar rim
            ctx.strokeStyle = Qt.alpha(Kirigami.Theme.textColor, 0.28)
            ctx.lineWidth = 1.2
            ctx.beginPath()
            ctx.arc(cx, cy, r, 0, Math.PI * 2)
            ctx.stroke()
        }
    }
}
