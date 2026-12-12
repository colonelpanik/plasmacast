import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid
import org.kde.plasma.components as PlasmaComponents
import org.colonelpanik.plasmacast.core

MouseArea {
    id: compactRoot

    required property WeatherController controller
    signal toggleExpandedRequested()

    readonly property bool isVertical: Plasmoid.formFactor === PlasmaCore.Types.Vertical
    readonly property string mode: Plasmoid.configuration.compactDisplayMode || "icon_temp"
    readonly property bool symbolic: Boolean(Plasmoid.configuration.useSymbolicIcon)
    readonly property bool hasAlertBadge: Boolean(Plasmoid.configuration.showAlertDot) && controller.alertCount > 0
    readonly property bool alertSevere: {
        if (controller.activeAlerts.length === 0) return false
        const sev = controller.activeAlerts[0].severity || ""
        return sev === "Extreme" || sev === "Severe"
    }

    Layout.minimumWidth: isVertical ? -1 : compactRow.implicitWidth + Kirigami.Units.smallSpacing * 2
    Layout.preferredWidth: Layout.minimumWidth
    Layout.minimumHeight: isVertical ? compactCol.implicitHeight + Kirigami.Units.smallSpacing * 2 : -1
    Layout.preferredHeight: Layout.minimumHeight

    hoverEnabled: true
    onClicked: compactRoot.toggleExpandedRequested()
    onWheel: (wheel) => {
        if (controller.savedLocations.count > 1 && wheel.angleDelta.y !== 0) {
            controller.cycleLocation(wheel.angleDelta.y > 0 ? -1 : 1)
            wheel.accepted = true
        }
    }

    RowLayout {
        id: compactRow
        visible: !compactRoot.isVertical
        anchors.centerIn: parent
        spacing: Kirigami.Units.smallSpacing

        Item {
            Layout.preferredWidth: Math.min(compactRoot.height * 0.8, Kirigami.Units.iconSizes.medium)
            Layout.preferredHeight: Layout.preferredWidth

            Kirigami.Icon {
                anchors.fill: parent
                source: compactRoot.controller.currentWeather.valid
                    ? compactRoot.controller.currentWeather.iconName : "weather-few-clouds"
                isMask: compactRoot.symbolic
                color: Kirigami.Theme.textColor
            }

            Rectangle {
                visible: compactRoot.hasAlertBadge
                anchors.top: parent.top
                anchors.right: parent.right
                width: 7
                height: 7
                radius: 3.5
                color: compactRoot.alertSevere ? ThemeTokens.alertSevere : ThemeTokens.alertModerate
                border.color: Kirigami.Theme.backgroundColor
                border.width: 1
            }
        }

        PlasmaComponents.Label {
            visible: compactRoot.mode !== "icon_only"
            text: compactRoot.controller.currentWeather.valid
                ? compactRoot.controller.formatTemp(compactRoot.controller.currentWeather.temperatureC, false)
                : "--°"
            font.bold: true
        }

        Rectangle {
            visible: Boolean(Plasmoid.configuration.showAqiInPanel) && compactRoot.controller.currentUsAqi >= 0
            radius: 4
            color: Qt.alpha(ThemeTokens.aqiColor(compactRoot.controller.currentUsAqi), 0.30)
            implicitWidth: panelAqiLbl.implicitWidth + 8
            implicitHeight: panelAqiLbl.implicitHeight + 2
            PlasmaComponents.Label {
                id: panelAqiLbl
                anchors.centerIn: parent
                text: "AQI " + compactRoot.controller.currentUsAqi
                font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                font.bold: true
            }
        }

        PlasmaComponents.Label {
            visible: compactRoot.mode === "icon_temp_city" && compactRoot.controller.activeLocation.name !== ""
            text: compactRoot.controller.activeLocation.name
            opacity: 0.8
            elide: Text.ElideRight
            Layout.maximumWidth: Kirigami.Units.gridUnit * 6
        }
    }

    ColumnLayout {
        id: compactCol
        visible: compactRoot.isVertical
        anchors.centerIn: parent
        spacing: 2

        Item {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: Math.min(compactRoot.width * 0.8, Kirigami.Units.iconSizes.medium)
            Layout.preferredHeight: Layout.preferredWidth

            Kirigami.Icon {
                anchors.fill: parent
                source: compactRoot.controller.currentWeather.valid
                    ? compactRoot.controller.currentWeather.iconName : "weather-few-clouds"
                isMask: compactRoot.symbolic
                color: Kirigami.Theme.textColor
            }

            Rectangle {
                visible: compactRoot.hasAlertBadge
                anchors.top: parent.top
                anchors.right: parent.right
                width: 7
                height: 7
                radius: 3.5
                color: compactRoot.alertSevere ? ThemeTokens.alertSevere : ThemeTokens.alertModerate
                border.color: Kirigami.Theme.backgroundColor
                border.width: 1
            }
        }

        PlasmaComponents.Label {
            Layout.alignment: Qt.AlignHCenter
            visible: compactRoot.mode !== "icon_only"
            text: compactRoot.controller.currentWeather.valid
                ? compactRoot.controller.formatTemp(compactRoot.controller.currentWeather.temperatureC, false)
                : "--°"
            font.bold: true
            font.pointSize: Kirigami.Theme.smallFont.pointSize
        }
    }
}
