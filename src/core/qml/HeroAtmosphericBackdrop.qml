import QtQuick
import org.kde.kirigami as Kirigami

Rectangle {
    id: root

    property int wmoCode: 0
    property bool isDay: true
    property bool validWeather: true
    property bool ambientEnabled: true
    property bool compact: false
    property real tintStrength: 1.0

    readonly property bool isDark: Kirigami.Theme.backgroundColor.hslLightness < 0.5
    readonly property var heroColors: validWeather
        ? ThemeTokens.heroPalette(wmoCode, isDay, isDark)
        : ({
            ambientKind: "clouds",
            startColor: Qt.alpha(Kirigami.Theme.highlightColor, 0.20),
            endColor: Qt.alpha(Kirigami.Theme.alternateBackgroundColor, 0.82),
            borderColor: Qt.alpha(Kirigami.Theme.highlightColor, 0.30)
        })

    property color startColor: tintStrength < 1.0
        ? Qt.alpha(heroColors.startColor, heroColors.startColor.a * tintStrength)
        : heroColors.startColor
    property color endColor: tintStrength < 1.0
        ? Qt.alpha(heroColors.endColor, heroColors.endColor.a * tintStrength)
        : heroColors.endColor
    property color strokeColor: heroColors.borderColor

    Behavior on startColor { ColorAnimation { duration: ThemeTokens.animDuration(450); easing.type: Easing.InOutQuad } }
    Behavior on endColor { ColorAnimation { duration: ThemeTokens.animDuration(450); easing.type: Easing.InOutQuad } }
    Behavior on strokeColor { ColorAnimation { duration: ThemeTokens.animDuration(450); easing.type: Easing.InOutQuad } }

    clip: true
    radius: compact ? ThemeTokens.radiusMd : ThemeTokens.radiusHero
    border.color: strokeColor
    gradient: Gradient {
        orientation: Gradient.Horizontal
        GradientStop { position: 0.0; color: root.startColor }
        GradientStop { position: 1.0; color: root.endColor }
    }

    Canvas {
        id: ambientCanvas
        anchors.fill: parent
        visible: root.ambientEnabled && root.validWeather && width > 20 && height > 20
        opacity: root.compact ? 0.55 : 0.72

        property real phase: 0.0
        readonly property string kind: root.heroColors.ambientKind || "clouds"
        readonly property bool animateParticles: visible && root.visible && ThemeTokens.animDuration(1) > 0
            && (kind === "snow" || kind === "rain" || kind === "storm" || kind === "clear-night")

        onKindChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onVisibleChanged: if (visible) requestPaint()

        Timer {
            interval: 48
            repeat: true
            running: ambientCanvas.animateParticles
            onTriggered: {
                ambientCanvas.phase = (ambientCanvas.phase + 0.022) % 1000.0
                ambientCanvas.requestPaint()
            }
        }

        onPaint: {
            const ctx = getContext("2d")
            const w = width
            const h = height
            if (w <= 0 || h <= 0) return
            ctx.clearRect(0, 0, w, h)

            const k = kind
            const t = phase

            if (k === "clear-day") {
                const cx = w * 0.84
                const cy = h * 0.22
                const r = Math.max(w, h) * 0.42
                const grad = ctx.createRadialGradient(cx, cy, 4, cx, cy, r)
                grad.addColorStop(0.0, root.isDark ? "rgba(251, 191, 36, 0.20)" : "rgba(251, 191, 36, 0.24)")
                grad.addColorStop(0.5, root.isDark ? "rgba(251, 191, 36, 0.06)" : "rgba(251, 191, 36, 0.08)")
                grad.addColorStop(1.0, "rgba(251, 191, 36, 0.0)")
                ctx.fillStyle = grad
                ctx.fillRect(0, 0, w, h)
                return
            }

            if (k === "clear-night") {
                const count = root.compact ? 14 : 26
                for (let i = 0; i < count; ++i) {
                    const sx = ((i * 73.13) % 1.0) * w
                    const sy = ((i * 39.71) % 0.82) * h
                    const twinkle = 0.25 + 0.55 * (0.5 + 0.5 * Math.sin(t * 2.4 + i * 1.7))
                    const sr = (i % 4 === 0) ? 1.5 : 1.0
                    ctx.fillStyle = root.isDark
                        ? ("rgba(226, 232, 240, " + (twinkle * 0.55).toFixed(3) + ")")
                        : ("rgba(71, 85, 105, " + (twinkle * 0.35).toFixed(3) + ")")
                    ctx.beginPath()
                    ctx.arc(sx, sy, sr, 0, Math.PI * 2)
                    ctx.fill()
                }
                return
            }

            if (k === "snow") {
                const count = root.compact ? 16 : 28
                for (let i = 0; i < count; ++i) {
                    const seedX = (i * 0.3719) % 1.0
                    const seedY = (i * 0.6181) % 1.0
                    const speed = 0.28 + (i % 5) * 0.08
                    const y = ((seedY + t * speed * 0.45) % 1.0) * h
                    const drift = Math.sin(t * 1.6 + i * 1.3) * 10
                    const x = ((seedX * w + drift) % w + w) % w
                    const r = 1.1 + (i % 3) * 0.65
                    ctx.fillStyle = root.isDark ? "rgba(224, 242, 254, 0.34)" : "rgba(255, 255, 255, 0.55)"
                    ctx.beginPath()
                    ctx.arc(x, y, r, 0, Math.PI * 2)
                    ctx.fill()
                }
                return
            }

            if (k === "rain" || k === "storm") {
                const count = root.compact ? 16 : 28
                ctx.strokeStyle = k === "storm"
                    ? (root.isDark ? "rgba(196, 181, 253, 0.24)" : "rgba(109, 40, 217, 0.22)")
                    : (root.isDark ? "rgba(125, 211, 252, 0.24)" : "rgba(2, 132, 199, 0.22)")
                ctx.lineWidth = 1.1
                ctx.lineCap = "round"
                for (let i = 0; i < count; ++i) {
                    const seedX = (i * 0.413) % 1.0
                    const seedY = (i * 0.729) % 1.0
                    const speed = 1.1 + (i % 4) * 0.25
                    const y = ((seedY + t * speed * 0.85) % 1.0) * (h + 24) - 12
                    const x = ((seedX * w - y * 0.18) % w + w) % w
                    ctx.beginPath()
                    ctx.moveTo(x, y)
                    ctx.lineTo(x - 3.2, y + 11)
                    ctx.stroke()
                }
                return
            }

            // Subtle atmospheric mist band for clouds / fog
            const mistGrad = ctx.createLinearGradient(0, h * 0.35, w, h)
            mistGrad.addColorStop(0.0, "rgba(255, 255, 255, 0.0)")
            mistGrad.addColorStop(0.5, root.isDark ? "rgba(203, 213, 225, 0.06)" : "rgba(255, 255, 255, 0.16)")
            mistGrad.addColorStop(1.0, "rgba(255, 255, 255, 0.0)")
            ctx.fillStyle = mistGrad
            ctx.fillRect(0, 0, w, h)
        }
    }
}
