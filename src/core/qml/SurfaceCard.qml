import QtQuick
import org.kde.kirigami as Kirigami

Rectangle {
    id: root

    property real fillAlpha: 0.72
    property real borderAlpha: 0.10
    property bool floating: false

    radius: ThemeTokens.radiusLg
    color: floating ? ThemeTokens.floatingFill(fillAlpha) : ThemeTokens.cardFill(fillAlpha)
    border.color: ThemeTokens.subtleBorder(borderAlpha)
}
