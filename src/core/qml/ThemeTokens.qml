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
    readonly property color forecastAdvect: "#a855f7"
    readonly property color pinInspect: "#f97316"
    readonly property color pinSecondary: "#14b8a6"
    readonly property color goldenHourAm: "#fbbf24"
    readonly property color goldenHourPm: "#fb923c"
    readonly property color stargazingGood: "#4ade80"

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
}
