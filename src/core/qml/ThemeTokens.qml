pragma Singleton
import QtQuick
import org.kde.kirigami as Kirigami

QtObject {
    // Corner radii
    readonly property int radiusSm: 6
    readonly property int radiusMd: 10
    readonly property int radiusLg: 12
    readonly property int radiusHero: 14

    // Semantic status & atmospheric colors
    readonly property color alertSevere: "#ef4444"
    readonly property color alertModerate: "#f59e0b"
    readonly property color precipRain: "#38bdf8"
    readonly property color precipSnow: "#e0f2fe"
    readonly property color precipSleet: "#c084fc"
    readonly property color precipStorm: "#f59e0b"
    readonly property color forecastModel: "#f59e0b"
    readonly property color forecastBlend: "#14b8a6"
    readonly property color forecastAdvect: "#a855f7"
    readonly property color pinInspect: "#f97316"
    readonly property color pinSecondary: "#14b8a6"
    readonly property color goldenHourAm: "#fbbf24"
    readonly property color goldenHourPm: "#fb923c"
    readonly property color stargazingGood: "#4ade80"

    // Respects KDE global reduced-motion / disabled animations
    function animDuration(ms) {
        return Kirigami.Units.longDuration > 0 ? ms : 0
    }

    // Surface helpers
    function cardFill(alpha) {
        return Qt.alpha(Kirigami.Theme.alternateBackgroundColor, alpha !== undefined ? alpha : 0.72)
    }

    function floatingFill(alpha) {
        return Qt.alpha(Kirigami.Theme.backgroundColor, alpha !== undefined ? alpha : 0.92)
    }

    function subtleBorder(alpha) {
        return Qt.alpha(Kirigami.Theme.textColor, alpha !== undefined ? alpha : 0.12)
    }

    function aqiColor(aqi) {
        if (aqi <= 50) return "#22c55e"
        if (aqi <= 100) return "#eab308"
        if (aqi <= 150) return "#f97316"
        return alertSevere
    }

    // Absolute Celsius meteorological color ramp (freezing blue -> mild teal -> warm amber -> hot coral)
    function tempColor(tempC) {
        const stops = [
            [-20, 37, 99, 235],
            [-8, 56, 189, 248],
            [0, 103, 232, 249],
            [9, 45, 212, 191],
            [17, 250, 204, 21],
            [25, 251, 146, 60],
            [34, 239, 68, 68]
        ]
        if (tempC <= stops[0][0]) {
            return Qt.rgba(stops[0][1] / 255, stops[0][2] / 255, stops[0][3] / 255, 1)
        }
        for (let i = 1; i < stops.length; ++i) {
            if (tempC <= stops[i][0]) {
                const t = (tempC - stops[i - 1][0]) / (stops[i][0] - stops[i - 1][0])
                const r = (stops[i - 1][1] + (stops[i][1] - stops[i - 1][1]) * t) / 255
                const g = (stops[i - 1][2] + (stops[i][2] - stops[i - 1][2]) * t) / 255
                const b = (stops[i - 1][3] + (stops[i][3] - stops[i - 1][3]) * t) / 255
                return Qt.rgba(r, g, b, 1)
            }
        }
        const last = stops[stops.length - 1]
        return Qt.rgba(last[1] / 255, last[2] / 255, last[3] / 255, 1)
    }

    // Weather- and time-responsive atmospheric hero card palette
    function heroPalette(wmoCode, isDay, isDark) {
        const code = Number(wmoCode) || 0
        const day = isDay !== false
        const dark = isDark !== false

        let kind = "clouds"
        if (code >= 95) {
            kind = "storm"
        } else if ((code >= 71 && code <= 77) || code === 85 || code === 86) {
            kind = "snow"
        } else if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) {
            kind = "rain"
        } else if (code === 45 || code === 48) {
            kind = "fog"
        } else if (code <= 1) {
            kind = day ? "clear-day" : "clear-night"
        } else {
            kind = day ? "clouds" : "clear-night"
        }

        if (kind === "clear-day") {
            return {
                ambientKind: kind,
                startColor: dark ? Qt.rgba(0.11, 0.30, 0.52, 0.62) : Qt.rgba(0.22, 0.56, 0.88, 0.24),
                endColor: dark ? Qt.rgba(0.56, 0.36, 0.14, 0.34) : Qt.rgba(0.96, 0.72, 0.28, 0.22),
                borderColor: dark ? Qt.rgba(0.98, 0.75, 0.28, 0.34) : Qt.rgba(0.15, 0.48, 0.82, 0.32)
            }
        }
        if (kind === "clear-night") {
            return {
                ambientKind: kind,
                startColor: dark ? Qt.rgba(0.10, 0.14, 0.34, 0.76) : Qt.rgba(0.16, 0.22, 0.48, 0.22),
                endColor: dark ? Qt.rgba(0.06, 0.09, 0.18, 0.86) : Qt.rgba(0.22, 0.28, 0.46, 0.14),
                borderColor: dark ? Qt.rgba(0.45, 0.55, 0.92, 0.34) : Qt.rgba(0.24, 0.32, 0.62, 0.30)
            }
        }
        if (kind === "storm") {
            return {
                ambientKind: kind,
                startColor: dark ? Qt.rgba(0.24, 0.16, 0.42, 0.68) : Qt.rgba(0.36, 0.24, 0.58, 0.24),
                endColor: dark ? Qt.rgba(0.11, 0.14, 0.22, 0.86) : Qt.rgba(0.20, 0.24, 0.34, 0.18),
                borderColor: dark ? Qt.rgba(0.68, 0.45, 0.96, 0.38) : Qt.rgba(0.45, 0.28, 0.72, 0.34)
            }
        }
        if (kind === "snow") {
            return {
                ambientKind: kind,
                startColor: dark ? Qt.rgba(0.14, 0.27, 0.38, 0.64) : Qt.rgba(0.36, 0.68, 0.88, 0.24),
                endColor: dark ? Qt.rgba(0.14, 0.18, 0.25, 0.84) : Qt.rgba(0.66, 0.82, 0.92, 0.20),
                borderColor: dark ? Qt.rgba(0.68, 0.88, 0.98, 0.32) : Qt.rgba(0.28, 0.58, 0.78, 0.32)
            }
        }
        if (kind === "rain") {
            return {
                ambientKind: kind,
                startColor: dark ? Qt.rgba(0.09, 0.26, 0.36, 0.66) : Qt.rgba(0.14, 0.50, 0.68, 0.24),
                endColor: dark ? Qt.rgba(0.10, 0.15, 0.22, 0.86) : Qt.rgba(0.20, 0.34, 0.46, 0.18),
                borderColor: dark ? Qt.rgba(0.22, 0.74, 0.97, 0.34) : Qt.rgba(0.12, 0.52, 0.74, 0.32)
            }
        }
        // Clouds / fog
        return {
            ambientKind: kind,
            startColor: dark ? Qt.rgba(0.16, 0.22, 0.30, 0.64) : Qt.rgba(0.34, 0.44, 0.56, 0.20),
            endColor: dark ? Qt.rgba(0.11, 0.14, 0.19, 0.84) : Qt.rgba(0.42, 0.48, 0.56, 0.12),
            borderColor: dark ? Qt.rgba(0.58, 0.68, 0.80, 0.26) : Qt.rgba(0.32, 0.42, 0.54, 0.26)
        }
    }
}
