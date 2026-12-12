import QtQuick
import org.kde.kirigami as Kirigami

Item {
    id: root

    property real directionDeg: 0
    implicitWidth: 34
    implicitHeight: 34

    Canvas {
        id: ringCanvas
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            const w = width
            const h = height
            const cx = w * 0.5
            const cy = h * 0.5
            const r = Math.min(w, h) * 0.5 - 3
            ctx.clearRect(0, 0, w, h)

            ctx.strokeStyle = Qt.alpha(Kirigami.Theme.textColor, 0.34)
            ctx.lineWidth = 1.5
            ctx.beginPath()
            ctx.arc(cx, cy, r, 0, Math.PI * 2)
            ctx.stroke()

            // Cardinal ticks (N accented)
            for (let i = 0; i < 4; ++i) {
                const a = (i * Math.PI * 0.5) - Math.PI * 0.5
                const inner = i === 0 ? r - 3.5 : r - 2.2
                ctx.strokeStyle = i === 0
                    ? Qt.alpha(Kirigami.Theme.highlightColor, 0.85)
                    : Qt.alpha(Kirigami.Theme.textColor, 0.3)
                ctx.lineWidth = i === 0 ? 1.8 : 1.1
                ctx.beginPath()
                ctx.moveTo(cx + Math.cos(a) * inner, cy + Math.sin(a) * inner)
                ctx.lineTo(cx + Math.cos(a) * (r + 1), cy + Math.sin(a) * (r + 1))
                ctx.stroke()
            }
        }
    }

    // Wind arrow points in the direction wind flows toward (meteorological + 180°)
    Item {
        anchors.centerIn: parent
        width: 18
        height: 18
        rotation: (root.directionDeg + 180) % 360
        Behavior on rotation {
            RotationAnimation {
                duration: ThemeTokens.animDuration(320)
                direction: RotationAnimation.Shortest
                easing.type: Easing.OutCubic
            }
        }

        Canvas {
            anchors.fill: parent
            onPaint: {
                const ctx = getContext("2d")
                const w = width
                const h = height
                const cx = w * 0.5
                ctx.clearRect(0, 0, w, h)

                ctx.fillStyle = Kirigami.Theme.highlightColor
                ctx.beginPath()
                ctx.moveTo(cx, 1)
                ctx.lineTo(cx + 4.5, h - 2.5)
                ctx.lineTo(cx, h - 5.5)
                ctx.lineTo(cx - 4.5, h - 2.5)
                ctx.closePath()
                ctx.fill()
            }
        }
    }
}
