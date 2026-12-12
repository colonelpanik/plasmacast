import QtQuick
import org.kde.kirigami as Kirigami

Item {
    id: root

    property real progress: -1.0 // -1 when night; 0..1 between sunrise & sunset
    property real goldenFraction: 0.14

    implicitHeight: 20
    anchors.left: parent ? parent.left : undefined
    anchors.right: parent ? parent.right : undefined

    onProgressChanged: solarCanvas.requestPaint()
    onGoldenFractionChanged: solarCanvas.requestPaint()

    Canvas {
        id: solarCanvas
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            const w = width
            const h = height
            if (w <= 16 || h <= 6) return
            ctx.clearRect(0, 0, w, h)

            const padX = 6
            const baseY = h - 4
            const spanX = w - padX * 2
            const peakH = Math.max(8, h - 8)

            function arcPoint(t) {
                const x = padX + spanX * t
                const y = baseY - Math.sin(Math.PI * t) * peakH
                return { x: x, y: y }
            }

            // Horizon baseline
            ctx.strokeStyle = Qt.alpha(Kirigami.Theme.textColor, 0.16)
            ctx.lineWidth = 1
            ctx.beginPath()
            ctx.moveTo(padX, baseY)
            ctx.lineTo(w - padX, baseY)
            ctx.stroke()

            // Full solar arc
            ctx.strokeStyle = Qt.alpha(Kirigami.Theme.textColor, 0.24)
            ctx.lineWidth = 1.6
            ctx.beginPath()
            for (let i = 0; i <= 32; ++i) {
                const pt = arcPoint(i / 32)
                if (i === 0) ctx.moveTo(pt.x, pt.y)
                else ctx.lineTo(pt.x, pt.y)
            }
            ctx.stroke()

            // Golden hour ticks near both ends
            const gf = Math.max(0.06, Math.min(0.42, root.goldenFraction))
            const ticks = [gf, 1.0 - gf]
            ctx.fillStyle = ThemeTokens.goldenHourPm
            for (let k = 0; k < ticks.length; ++k) {
                const tp = arcPoint(ticks[k])
                ctx.beginPath()
                ctx.arc(tp.x, tp.y, 1.8, 0, Math.PI * 2)
                ctx.fill()
            }

            // Elapsed sunlit arc + glowing sun marker during daytime
            if (root.progress >= 0.0 && root.progress <= 1.0) {
                const p = root.progress
                ctx.strokeStyle = ThemeTokens.goldenHourAm
                ctx.lineWidth = 2.0
                ctx.beginPath()
                const steps = Math.max(2, Math.round(32 * p))
                for (let i = 0; i <= steps; ++i) {
                    const pt = arcPoint((i / steps) * p)
                    if (i === 0) ctx.moveTo(pt.x, pt.y)
                    else ctx.lineTo(pt.x, pt.y)
                }
                ctx.stroke()

                const sp = arcPoint(p)
                ctx.fillStyle = Qt.alpha(ThemeTokens.goldenHourAm, 0.28)
                ctx.beginPath()
                ctx.arc(sp.x, sp.y, 6, 0, Math.PI * 2)
                ctx.fill()

                ctx.fillStyle = ThemeTokens.goldenHourAm
                ctx.beginPath()
                ctx.arc(sp.x, sp.y, 3.3, 0, Math.PI * 2)
                ctx.fill()
            }
        }
    }
}
