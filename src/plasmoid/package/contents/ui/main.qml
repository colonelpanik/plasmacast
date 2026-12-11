import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid
import org.kde.plasma.components as PlasmaComponents
import org.colonelpanik.plasmacast.core

PlasmoidItem {
    id: root

    WeatherController {
        id: weatherController
    }

    Plasmoid.icon: weatherController.currentWeather.valid ? weatherController.currentWeather.iconName : "weather-few-clouds"
    Plasmoid.backgroundHints: (Plasmoid.formFactor === PlasmaCore.Types.Planar && Plasmoid.configuration.desktopTransparentBackground)
        ? PlasmaCore.Types.ShadowBackground
        : PlasmaCore.Types.DefaultBackground
    toolTipMainText: {
        if (!weatherController.activeLocation || weatherController.activeLocation.name === "") {
            return "PlasmaCast"
        }
        if (!weatherController.currentWeather.valid) {
            return weatherController.activeLocation.name
        }
        return weatherController.activeLocation.name + " — " + weatherController.formatTemp(weatherController.currentWeather.temperatureC)
    }
    toolTipSubText: {
        if (!weatherController.currentWeather.valid) {
            return weatherController.loading ? "Updating weather..." : "Click to search for your city"
        }
        let lines = []
        lines.push(weatherController.currentWeather.conditionText
            + " • Feels " + weatherController.formatTemp(weatherController.currentWeather.feelsLikeC)
            + " • H: " + weatherController.formatTemp(weatherController.todayHighC, false)
            + " / L: " + weatherController.formatTemp(weatherController.todayLowC, false))
        let second = "Wind " + weatherController.formatWind(weatherController.currentWeather.windSpeedKmh)
            + " " + weatherController.formatWindDirection(weatherController.currentWeather.windDirectionDeg)
            + " • Humidity " + weatherController.currentWeather.humidity + "%"
        if (weatherController.currentUsAqi >= 0) {
            second += " • AQI " + weatherController.currentUsAqi + " (" + weatherController.currentAqiCategory + ")"
        }
        lines.push(second)
        if (weatherController.nextPrecipSummary !== "") {
            lines.push(weatherController.nextPrecipSummary)
        }
        if (weatherController.alertCount > 0) {
            const firstEv = weatherController.activeAlerts[0].event || "Weather Alert"
            lines.push("⚠ " + firstEv + (weatherController.alertCount > 1 ? (" (+" + (weatherController.alertCount - 1) + " more)") : ""))
        }
        if (weatherController.savedLocations.count > 1) {
            lines.push("Scroll wheel on icon to switch cities")
        }
        return lines.join("\n")
    }

    switchWidth: Kirigami.Units.gridUnit * 14
    switchHeight: Kirigami.Units.gridUnit * 16

    compactRepresentation: MouseArea {
        id: compactRoot

        readonly property bool isVertical: Plasmoid.formFactor === PlasmaCore.Types.Vertical
        readonly property string mode: Plasmoid.configuration.compactDisplayMode || "icon_temp"
        readonly property bool symbolic: Boolean(Plasmoid.configuration.useSymbolicIcon)
        readonly property bool hasAlertBadge: Boolean(Plasmoid.configuration.showAlertDot) && weatherController.alertCount > 0
        readonly property bool alertSevere: {
            if (weatherController.activeAlerts.length === 0) return false
            const sev = weatherController.activeAlerts[0].severity || ""
            return sev === "Extreme" || sev === "Severe"
        }

        Layout.minimumWidth: isVertical ? -1 : compactRow.implicitWidth + Kirigami.Units.smallSpacing * 2
        Layout.preferredWidth: Layout.minimumWidth
        Layout.minimumHeight: isVertical ? compactCol.implicitHeight + Kirigami.Units.smallSpacing * 2 : -1
        Layout.preferredHeight: Layout.minimumHeight

        hoverEnabled: true
        onClicked: root.expanded = !root.expanded
        onWheel: (wheel) => {
            if (weatherController.savedLocations.count > 1 && wheel.angleDelta.y !== 0) {
                weatherController.cycleLocation(wheel.angleDelta.y > 0 ? -1 : 1)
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
                    source: weatherController.currentWeather.valid ? weatherController.currentWeather.iconName : "weather-few-clouds"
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
                    color: compactRoot.alertSevere ? "#ef4444" : "#f59e0b"
                    border.color: Kirigami.Theme.backgroundColor
                    border.width: 1
                }
            }

            PlasmaComponents.Label {
                visible: compactRoot.mode !== "icon_only"
                text: weatherController.currentWeather.valid
                    ? weatherController.formatTemp(weatherController.currentWeather.temperatureC, false)
                    : "--°"
                font.bold: true
            }

            Rectangle {
                visible: Boolean(Plasmoid.configuration.showAqiInPanel) && weatherController.currentUsAqi >= 0
                radius: 4
                color: {
                    const aqi = weatherController.currentUsAqi
                    if (aqi <= 50) return Qt.alpha("#22c55e", 0.28)
                    if (aqi <= 100) return Qt.alpha("#eab308", 0.28)
                    if (aqi <= 150) return Qt.alpha("#f97316", 0.32)
                    return Qt.alpha("#ef4444", 0.35)
                }
                implicitWidth: panelAqiLbl.implicitWidth + 8
                implicitHeight: panelAqiLbl.implicitHeight + 2
                PlasmaComponents.Label {
                    id: panelAqiLbl
                    anchors.centerIn: parent
                    text: "AQI " + weatherController.currentUsAqi
                    font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                    font.bold: true
                }
            }

            PlasmaComponents.Label {
                visible: compactRoot.mode === "icon_temp_city" && weatherController.activeLocation.name !== ""
                text: weatherController.activeLocation.name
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
                    source: weatherController.currentWeather.valid ? weatherController.currentWeather.iconName : "weather-few-clouds"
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
                    color: compactRoot.alertSevere ? "#ef4444" : "#f59e0b"
                    border.color: Kirigami.Theme.backgroundColor
                    border.width: 1
                }
            }

            PlasmaComponents.Label {
                Layout.alignment: Qt.AlignHCenter
                visible: compactRoot.mode !== "icon_only"
                text: weatherController.currentWeather.valid
                    ? weatherController.formatTemp(weatherController.currentWeather.temperatureC, false)
                    : "--°"
                font.bold: true
                font.pointSize: Kirigami.Theme.smallFont.pointSize
            }
        }
    }

    fullRepresentation: Item {
        id: fullRoot

        Layout.preferredWidth: Kirigami.Units.gridUnit * 25
        Layout.preferredHeight: Kirigami.Units.gridUnit * 31
        Layout.minimumWidth: Kirigami.Units.gridUnit * 20
        Layout.minimumHeight: Kirigami.Units.gridUnit * 24

        property int currentTab: Plasmoid.configuration.defaultTab || 0
        property bool alertsExpanded: false
        readonly property bool desktopGlassMode: Plasmoid.formFactor === PlasmaCore.Types.Planar
            && Boolean(Plasmoid.configuration.desktopTransparentBackground)

        // Frameless translucent desktop wallpaper card when placed directly on the desktop
        Rectangle {
            visible: fullRoot.desktopGlassMode
            anchors.fill: parent
            radius: 14
            color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.56)
            border.color: Qt.alpha(Kirigami.Theme.textColor, 0.16)

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Kirigami.Units.largeSpacing
                spacing: Kirigami.Units.smallSpacing

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    PlasmaComponents.Label {
                        Layout.fillWidth: true
                        text: weatherController.activeLocation && weatherController.activeLocation.name !== ""
                            ? weatherController.activeLocation.displayName : "PlasmaCast"
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    PlasmaComponents.ToolButton {
                        id: glassRefreshBtn
                        icon.name: "view-refresh"
                        display: PlasmaComponents.AbstractButton.IconOnly
                        text: "Refresh weather & radar"
                        enabled: !weatherController.loading
                        onClicked: weatherController.refreshAll()
                        PlasmaComponents.ToolTip {
                            text: glassRefreshBtn.text
                            delay: Kirigami.Units.toolTipDelay
                            visible: glassRefreshBtn.hovered && !glassRefreshBtn.pressed
                            y: glassRefreshBtn.height + Kirigami.Units.smallSpacing
                            x: glassRefreshBtn.width - implicitWidth
                        }
                    }
                    PlasmaComponents.ToolButton {
                        id: glassOpenAppBtn
                        icon.name: "window-new"
                        display: PlasmaComponents.AbstractButton.IconOnly
                        text: "Open PlasmaCast full app"
                        onClicked: weatherController.openFullApp("dashboard")
                        PlasmaComponents.ToolTip {
                            text: glassOpenAppBtn.text
                            delay: Kirigami.Units.toolTipDelay
                            visible: glassOpenAppBtn.hovered && !glassOpenAppBtn.pressed
                            y: glassOpenAppBtn.height + Kirigami.Units.smallSpacing
                            x: glassOpenAppBtn.width - implicitWidth
                        }
                    }
                }

                // Compact alert banner in desktop glass-card mode
                Rectangle {
                    id: glassAlertBanner
                    visible: weatherController.alertCount > 0
                    Layout.fillWidth: true
                    radius: 8
                    readonly property var firstAlert: weatherController.activeAlerts.length > 0 ? weatherController.activeAlerts[0] : ({})
                    readonly property bool severe: Boolean(firstAlert && (firstAlert.severity === "Extreme" || firstAlert.severity === "Severe"))
                    color: severe ? Qt.alpha("#ef4444", 0.24) : Qt.alpha("#f59e0b", 0.24)
                    border.color: severe ? Qt.alpha("#ef4444", 0.65) : Qt.alpha("#f59e0b", 0.65)
                    implicitHeight: glassAlertRow.implicitHeight + 10

                    RowLayout {
                        id: glassAlertRow
                        anchors.fill: parent
                        anchors.margins: 5
                        spacing: 6
                        Kirigami.Icon {
                            source: "dialog-warning"
                            color: glassAlertBanner.severe ? "#ef4444" : "#f59e0b"
                            implicitWidth: 16
                            implicitHeight: 16
                        }
                        PlasmaComponents.Label {
                            Layout.fillWidth: true
                            text: {
                                const ev = glassAlertBanner.firstAlert.headline || glassAlertBanner.firstAlert.event || "Weather Alert"
                                return weatherController.alertCount > 1
                                    ? (ev + " (+" + (weatherController.alertCount - 1) + ")")
                                    : ev
                            }
                            font.bold: true
                            font.pointSize: Kirigami.Theme.smallFont.pointSize
                            elide: Text.ElideRight
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: weatherController.openFullApp("dashboard")
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    Kirigami.Icon {
                        source: weatherController.currentWeather.valid ? weatherController.currentWeather.iconName : "weather-few-clouds"
                        Layout.preferredWidth: 58
                        Layout.preferredHeight: 58
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        PlasmaComponents.Label {
                            text: weatherController.currentWeather.valid
                                ? weatherController.formatTemp(weatherController.currentWeather.temperatureC) : "--°"
                            font.pointSize: Math.round(Kirigami.Theme.defaultFont.pointSize * 2.4)
                            font.bold: true
                        }
                        PlasmaComponents.Label {
                            text: weatherController.currentWeather.valid
                                ? (weatherController.currentWeather.conditionText
                                   + " • H: " + weatherController.formatTemp(weatherController.todayHighC, false)
                                   + " L: " + weatherController.formatTemp(weatherController.todayLowC, false))
                                : "Loading..."
                            font.pointSize: Kirigami.Theme.smallFont.pointSize
                            opacity: 0.85
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        PlasmaComponents.Label {
                            visible: weatherController.nextPrecipSummary !== ""
                            text: "💧 " + weatherController.nextPrecipSummary
                            font.pointSize: Kirigami.Theme.smallFont.pointSize
                            color: "#38bdf8"
                            font.bold: true
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Repeater {
                        model: weatherController.dailyModel
                        delegate: ColumnLayout {
                            required property int index
                            required property string dayLabel
                            required property string iconName
                            required property int tempMinDisplay
                            required property int tempMaxDisplay
                            visible: index < 5
                            Layout.fillWidth: true
                            spacing: 2
                            PlasmaComponents.Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: index === 0 ? "Today" : dayLabel.slice(0, 3)
                                font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                                opacity: 0.78
                            }
                            Kirigami.Icon {
                                Layout.alignment: Qt.AlignHCenter
                                source: iconName
                                implicitWidth: 20
                                implicitHeight: 20
                            }
                            PlasmaComponents.Label {
                                Layout.alignment: Qt.AlignHCenter
                                text: tempMaxDisplay + "° / " + tempMinDisplay + "°"
                                font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                                font.bold: true
                            }
                        }
                    }
                }
            }
        }

        ColumnLayout {
            visible: !fullRoot.desktopGlassMode
            anchors.fill: parent
            anchors.margins: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing

            // Header bar: city selector + refresh + launch full app
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing

                PlasmaComponents.ComboBox {
                    id: cityCombo
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    model: weatherController.savedLocations
                    textRole: "displayName"
                    currentIndex: weatherController.settings.activeLocationIndex
                    onActivated: (idx) => weatherController.selectLocation(idx)
                }

                PlasmaComponents.ToolButton {
                    id: headerRefreshBtn
                    icon.name: "view-refresh"
                    display: PlasmaComponents.AbstractButton.IconOnly
                    text: "Refresh weather & radar"
                    enabled: !weatherController.loading
                    onClicked: {
                        weatherController.refreshWeather()
                        weatherController.radarModel.refresh()
                    }
                    PlasmaComponents.ToolTip {
                        text: headerRefreshBtn.text
                        delay: Kirigami.Units.toolTipDelay
                        visible: headerRefreshBtn.hovered && !headerRefreshBtn.pressed
                        y: headerRefreshBtn.height + Kirigami.Units.smallSpacing
                        x: headerRefreshBtn.width - implicitWidth
                    }
                }

                PlasmaComponents.ToolButton {
                    id: headerOpenAppBtn
                    icon.name: "window-new"
                    display: PlasmaComponents.AbstractButton.IconOnly
                    text: "Open PlasmaCast full app"
                    onClicked: weatherController.openFullApp(fullRoot.currentTab === 1 ? "maps" : "dashboard")
                    PlasmaComponents.ToolTip {
                        text: headerOpenAppBtn.text
                        delay: Kirigami.Units.toolTipDelay
                        visible: headerOpenAppBtn.hovered && !headerOpenAppBtn.pressed
                        y: headerOpenAppBtn.height + Kirigami.Units.smallSpacing
                        x: headerOpenAppBtn.width - implicitWidth
                    }
                }
            }

            // Tab bar
            PlasmaComponents.TabBar {
                id: tabBar
                Layout.fillWidth: true
                currentIndex: fullRoot.currentTab
                onCurrentIndexChanged: fullRoot.currentTab = currentIndex

                PlasmaComponents.TabButton {
                    text: "Overview"
                    icon.name: "weather-few-clouds"
                }
                PlasmaComponents.TabButton {
                    text: "Radar"
                    icon.name: "globe"
                }
                PlasmaComponents.TabButton {
                    text: "Cities"
                    icon.name: "mark-location"
                }
            }

            // Error notice
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: weatherController.errorString !== ""
                type: Kirigami.MessageType.Warning
                text: weatherController.errorString
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: fullRoot.currentTab

                // TAB 0: Overview
                Flickable {
                    clip: true
                    contentWidth: width
                    contentHeight: overviewCol.implicitHeight + Kirigami.Units.largeSpacing
                    boundsBehavior: Flickable.StopAtBounds

                    ColumnLayout {
                        id: overviewCol
                        width: parent.width
                        spacing: Kirigami.Units.smallSpacing

                        // Expandable severe weather alert banner
                        Rectangle {
                            id: widgetAlertBanner
                            visible: weatherController.alertCount > 0
                            Layout.fillWidth: true
                            radius: 8
                            readonly property var firstAlert: weatherController.activeAlerts.length > 0 ? weatherController.activeAlerts[0] : ({})
                            readonly property bool severe: Boolean(firstAlert && (firstAlert.severity === "Extreme" || firstAlert.severity === "Severe"))
                            color: severe ? Qt.alpha("#ef4444", 0.18) : Qt.alpha("#f59e0b", 0.18)
                            border.color: severe ? Qt.alpha("#ef4444", 0.55) : Qt.alpha("#f59e0b", 0.55)
                            implicitHeight: widgetAlertCol.implicitHeight + 12

                            ColumnLayout {
                                id: widgetAlertCol
                                anchors.fill: parent
                                anchors.margins: 6
                                spacing: 6

                                Item {
                                    Layout.fillWidth: true
                                    implicitHeight: widgetAlertHeaderRow.implicitHeight

                                    RowLayout {
                                        id: widgetAlertHeaderRow
                                        anchors.fill: parent
                                        spacing: 6

                                        Kirigami.Icon {
                                            source: "dialog-warning"
                                            color: widgetAlertBanner.severe ? "#ef4444" : "#f59e0b"
                                            implicitWidth: 16
                                            implicitHeight: 16
                                        }
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 1
                                            PlasmaComponents.Label {
                                                Layout.fillWidth: true
                                                text: {
                                                    const ev = widgetAlertBanner.firstAlert.event || "Weather Alert"
                                                    return weatherController.alertCount > 1
                                                        ? (ev + " (+" + (weatherController.alertCount - 1) + ")")
                                                        : ev
                                                }
                                                font.bold: true
                                                font.pointSize: Kirigami.Theme.smallFont.pointSize
                                                elide: Text.ElideRight
                                            }
                                            PlasmaComponents.Label {
                                                visible: Boolean(widgetAlertBanner.firstAlert.area || widgetAlertBanner.firstAlert.expiresLabel)
                                                Layout.fillWidth: true
                                                text: {
                                                    const p = []
                                                    if (widgetAlertBanner.firstAlert.area) p.push(widgetAlertBanner.firstAlert.area)
                                                    if (widgetAlertBanner.firstAlert.expiresLabel) p.push("Until " + widgetAlertBanner.firstAlert.expiresLabel)
                                                    return p.join(" • ")
                                                }
                                                font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                                                opacity: 0.78
                                                elide: Text.ElideRight
                                            }
                                        }
                                        Kirigami.Icon {
                                            source: fullRoot.alertsExpanded ? "arrow-up" : "arrow-down"
                                            implicitWidth: 14
                                            implicitHeight: 14
                                            opacity: 0.75
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: fullRoot.alertsExpanded = !fullRoot.alertsExpanded
                                    }
                                }

                                ColumnLayout {
                                    visible: fullRoot.alertsExpanded
                                    Layout.fillWidth: true
                                    spacing: 6

                                    Repeater {
                                        model: weatherController.activeAlerts
                                        delegate: Rectangle {
                                            required property var modelData
                                            Layout.fillWidth: true
                                            radius: 6
                                            color: Qt.alpha(Kirigami.Theme.backgroundColor, 0.55)
                                            border.color: Qt.alpha(Kirigami.Theme.textColor, 0.12)
                                            implicitHeight: wAlertItemCol.implicitHeight + 10

                                            ColumnLayout {
                                                id: wAlertItemCol
                                                anchors.fill: parent
                                                anchors.margins: 6
                                                spacing: 2

                                                PlasmaComponents.Label {
                                                    Layout.fillWidth: true
                                                    text: modelData.headline || modelData.event || "Weather Alert"
                                                    font.bold: true
                                                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                                                    wrapMode: Text.WordWrap
                                                }
                                                PlasmaComponents.Label {
                                                    visible: Boolean(modelData.description && modelData.description.length > 0)
                                                    Layout.fillWidth: true
                                                    text: modelData.description || ""
                                                    font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                                                    opacity: 0.9
                                                    wrapMode: Text.WordWrap
                                                }
                                                PlasmaComponents.Label {
                                                    visible: Boolean(modelData.area || modelData.expiresLabel || modelData.source)
                                                    Layout.fillWidth: true
                                                    text: {
                                                        const parts = []
                                                        if (modelData.area) parts.push(modelData.area)
                                                        if (modelData.expiresLabel) parts.push("Expires " + modelData.expiresLabel)
                                                        if (modelData.source) parts.push(modelData.source)
                                                        return parts.join(" • ")
                                                    }
                                                    font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                                                    opacity: 0.7
                                                    wrapMode: Text.WordWrap
                                                }
                                            }
                                        }
                                    }

                                    PlasmaComponents.Button {
                                        Layout.alignment: Qt.AlignRight
                                        text: "Open Full App"
                                        icon.name: "window-new"
                                        onClicked: weatherController.openFullApp("dashboard")
                                    }
                                }
                            }
                        }

                        // Hero current weather card
                        Rectangle {
                            Layout.fillWidth: true
                            radius: 10
                            color: Qt.alpha(Kirigami.Theme.highlightColor, 0.14)
                            border.color: Qt.alpha(Kirigami.Theme.highlightColor, 0.25)
                            implicitHeight: heroRow.implicitHeight + Kirigami.Units.largeSpacing * 2

                            RowLayout {
                                id: heroRow
                                anchors.fill: parent
                                anchors.margins: Kirigami.Units.largeSpacing
                                spacing: Kirigami.Units.largeSpacing

                                Kirigami.Icon {
                                    source: weatherController.currentWeather.valid
                                        ? weatherController.currentWeather.iconName
                                        : "weather-few-clouds"
                                    Layout.preferredWidth: 56
                                    Layout.preferredHeight: 56
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    PlasmaComponents.Label {
                                        text: weatherController.currentWeather.valid
                                            ? weatherController.formatTemp(weatherController.currentWeather.temperatureC)
                                            : "--°"
                                        font.pointSize: Math.round(Kirigami.Theme.defaultFont.pointSize * 2.2)
                                        font.bold: true
                                    }

                                    PlasmaComponents.Label {
                                        text: weatherController.currentWeather.valid
                                            ? weatherController.currentWeather.conditionText
                                            : (weatherController.loading ? "Loading forecast..." : "No data")
                                        font.bold: true
                                        opacity: 0.9
                                    }

                                    PlasmaComponents.Label {
                                        visible: weatherController.currentWeather.valid
                                        text: "Feels " + weatherController.formatTemp(weatherController.currentWeather.feelsLikeC)
                                            + "  •  H: " + weatherController.formatTemp(weatherController.todayHighC, false)
                                            + "  L: " + weatherController.formatTemp(weatherController.todayLowC, false)
                                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                                        opacity: 0.75
                                    }

                                    Rectangle {
                                        visible: weatherController.nextPrecipSummary !== ""
                                        radius: 5
                                        color: Qt.alpha("#38bdf8", 0.22)
                                        border.color: Qt.alpha("#38bdf8", 0.45)
                                        implicitWidth: widgetPrecipLbl.implicitWidth + 12
                                        implicitHeight: widgetPrecipLbl.implicitHeight + 4
                                        PlasmaComponents.Label {
                                            id: widgetPrecipLbl
                                            anchors.centerIn: parent
                                            text: "💧 " + weatherController.nextPrecipSummary
                                            font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                                            font.bold: true
                                        }
                                    }
                                }
                            }
                        }

                        // Key metrics grid
                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            rowSpacing: Kirigami.Units.smallSpacing
                            columnSpacing: Kirigami.Units.smallSpacing

                            WeatherMetricTile {
                                Layout.fillWidth: true
                                title: "Wind"
                                iconName: "weather-windy"
                                value: weatherController.formatWind(weatherController.currentWeather.windSpeedKmh)
                                subtitle: weatherController.formatWindDirection(weatherController.currentWeather.windDirectionDeg)
                                    + " • Gusts " + weatherController.formatWind(weatherController.currentWeather.windGustsKmh)
                            }
                            WeatherMetricTile {
                                Layout.fillWidth: true
                                title: "Humidity"
                                iconName: "raindrop"
                                value: weatherController.currentWeather.humidity + "%"
                                subtitle: weatherController.dewPointComfortLabel
                            }
                            WeatherMetricTile {
                                Layout.fillWidth: true
                                title: "Pressure"
                                iconName: "speedometer"
                                value: weatherController.formatPressure(weatherController.currentWeather.pressureHpa)
                                subtitle: weatherController.pressureTrendLabel
                            }
                            WeatherMetricTile {
                                Layout.fillWidth: true
                                title: "UV & Sun"
                                iconName: "weather-clear"
                                value: "UV " + weatherController.currentWeather.uvIndex.toFixed(1)
                                subtitle: weatherController.todaySunrise + " – " + weatherController.todaySunset
                            }
                        }

                        // Hourly strip
                        PlasmaComponents.Label {
                            text: "Hourly Forecast"
                            font.bold: true
                            Layout.topMargin: 4
                        }

                        ListView {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 88
                            orientation: ListView.Horizontal
                            spacing: 6
                            clip: true
                            model: weatherController.hourlyModel

                            delegate: Rectangle {
                                required property string hourLabel
                                required property int temperatureDisplay
                                required property int precipitationProb
                                required property string iconName

                                width: 66
                                height: 84
                                radius: 8
                                color: Qt.alpha(Kirigami.Theme.alternateBackgroundColor, 0.7)
                                border.color: Qt.alpha(Kirigami.Theme.textColor, 0.08)

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 4
                                    spacing: 2

                                    PlasmaComponents.Label {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: hourLabel
                                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                                        opacity: 0.75
                                    }
                                    Kirigami.Icon {
                                        Layout.alignment: Qt.AlignHCenter
                                        source: iconName
                                        implicitWidth: 22
                                        implicitHeight: 22
                                    }
                                    PlasmaComponents.Label {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: temperatureDisplay + "°"
                                        font.bold: true
                                    }
                                    PlasmaComponents.Label {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: precipitationProb > 0 ? (precipitationProb + "%") : ""
                                        font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                                        color: Kirigami.Theme.highlightColor
                                    }
                                }
                            }
                        }

                        // Daily forecast
                        PlasmaComponents.Label {
                            text: "7-Day Forecast"
                            font.bold: true
                            Layout.topMargin: 4
                        }

                        Repeater {
                            model: weatherController.dailyModel

                            delegate: Rectangle {
                                required property int index
                                required property string dayLabel
                                required property string iconName
                                required property int tempMinDisplay
                                required property int tempMaxDisplay
                                required property int precipitationProb

                                visible: index < 7
                                Layout.fillWidth: true
                                implicitHeight: 36
                                radius: 6
                                color: index % 2 === 0
                                    ? Qt.alpha(Kirigami.Theme.alternateBackgroundColor, 0.45)
                                    : "transparent"

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 8
                                    anchors.rightMargin: 8
                                    spacing: 8

                                    PlasmaComponents.Label {
                                        Layout.preferredWidth: 74
                                        text: dayLabel
                                        font.bold: index === 0
                                        elide: Text.ElideRight
                                    }
                                    Kirigami.Icon {
                                        source: iconName
                                        implicitWidth: 22
                                        implicitHeight: 22
                                    }
                                    PlasmaComponents.Label {
                                        Layout.preferredWidth: 38
                                        text: precipitationProb > 0 ? (precipitationProb + "%") : ""
                                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                                        color: Kirigami.Theme.highlightColor
                                    }
                                    Item { Layout.fillWidth: true }
                                    PlasmaComponents.Label {
                                        text: tempMinDisplay + "°"
                                        opacity: 0.65
                                        Layout.preferredWidth: 34
                                        horizontalAlignment: Text.AlignRight
                                    }
                                    PlasmaComponents.Label {
                                        text: tempMaxDisplay + "°"
                                        font.bold: true
                                        Layout.preferredWidth: 34
                                        horizontalAlignment: Text.AlignRight
                                    }
                                }
                            }
                        }

                        PlasmaComponents.Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignRight
                            text: (weatherController.currentUsAqi >= 0 ? ("AQI " + weatherController.currentUsAqi + " • ") : "")
                                + weatherController.moonPhaseLabel
                                + " • Updated " + weatherController.lastUpdatedLabel
                            font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                            opacity: 0.62
                            elide: Text.ElideRight
                        }
                    }
                }

                // TAB 1: Native Lightweight Radar Map (no Chromium inside plasmashell!)
                ColumnLayout {
                    spacing: Kirigami.Units.smallSpacing

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 10
                        clip: true
                        border.color: Qt.alpha(Kirigami.Theme.textColor, 0.14)

                        NativeRadarMap {
                            anchors.fill: parent
                            controller: weatherController
                            compactControls: true
                        }
                    }

                    RadarTimelineBar {
                        Layout.fillWidth: true
                        controller: weatherController
                        compact: true
                    }

                    PlasmaComponents.Button {
                        Layout.fillWidth: true
                        text: "Open Full Moving Maps (Wind, Temp & HD Radar)"
                        icon.name: "globe"
                        onClicked: weatherController.openFullApp("maps")
                    }
                }

                // TAB 2: City Search & Saved Locations
                ColumnLayout {
                    spacing: Kirigami.Units.smallSpacing

                    CitySearchField {
                        Layout.fillWidth: true
                        controller: weatherController
                        onLocationAdded: fullRoot.currentTab = 0
                    }

                    PlasmaComponents.Button {
                        Layout.fillWidth: true
                        text: weatherController.detectingLocation ? "Detecting Location..." : "Detect My Location"
                        icon.name: "mark-location"
                        enabled: !weatherController.detectingLocation
                        onClicked: weatherController.detectCurrentLocation()
                    }

                    PlasmaComponents.Label {
                        visible: weatherController.detectLocationError !== ""
                        Layout.fillWidth: true
                        text: weatherController.detectLocationError
                        color: Kirigami.Theme.negativeTextColor
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        wrapMode: Text.WordWrap
                    }

                    PlasmaComponents.Label {
                        text: "Saved Cities"
                        font.bold: true
                        Layout.topMargin: 4
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 4
                        model: weatherController.savedLocations

                        delegate: Rectangle {
                            required property int index
                            required property string displayName
                            required property bool isActive
                            required property bool hasWeather
                            required property string tempShort
                            required property string conditionText
                            required property string iconName
                            required property string localTimeText

                            width: ListView.view.width
                            height: 52
                            radius: 8
                            color: isActive
                                ? Qt.alpha(Kirigami.Theme.highlightColor, 0.22)
                                : Qt.alpha(Kirigami.Theme.alternateBackgroundColor, 0.6)
                            border.color: isActive
                                ? Kirigami.Theme.highlightColor
                                : Qt.alpha(Kirigami.Theme.textColor, 0.08)

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 6
                                spacing: 6

                                MouseArea {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        weatherController.selectLocation(index)
                                        fullRoot.currentTab = 0
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        spacing: 8
                                        Kirigami.Icon {
                                            source: hasWeather ? iconName : (isActive ? "emblem-favorite" : "mark-location")
                                            implicitWidth: 22
                                            implicitHeight: 22
                                        }
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 1
                                            PlasmaComponents.Label {
                                                Layout.fillWidth: true
                                                text: displayName
                                                font.bold: isActive
                                                elide: Text.ElideRight
                                            }
                                            PlasmaComponents.Label {
                                                Layout.fillWidth: true
                                                text: localTimeText + (hasWeather && conditionText !== "" ? ("  •  " + conditionText) : "")
                                                font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                                                opacity: 0.7
                                                elide: Text.ElideRight
                                            }
                                        }
                                        PlasmaComponents.Label {
                                            visible: hasWeather && tempShort !== ""
                                            text: tempShort
                                            font.bold: true
                                            font.pointSize: Math.round(Kirigami.Theme.defaultFont.pointSize * 1.15)
                                        }
                                    }
                                }

                                PlasmaComponents.ToolButton {
                                    visible: weatherController.savedLocations.count > 1
                                    icon.name: "arrow-up"
                                    enabled: index > 0
                                    onClicked: weatherController.moveLocation(index, index - 1)
                                    PlasmaComponents.ToolTip.delay: Kirigami.Units.toolTipDelay
                                    PlasmaComponents.ToolTip.visible: hovered && !pressed
                                    PlasmaComponents.ToolTip.text: "Move up"
                                }

                                PlasmaComponents.ToolButton {
                                    visible: weatherController.savedLocations.count > 1
                                    icon.name: "arrow-down"
                                    enabled: index < weatherController.savedLocations.count - 1
                                    onClicked: weatherController.moveLocation(index, index + 1)
                                    PlasmaComponents.ToolTip.delay: Kirigami.Units.toolTipDelay
                                    PlasmaComponents.ToolTip.visible: hovered && !pressed
                                    PlasmaComponents.ToolTip.text: "Move down"
                                }

                                PlasmaComponents.ToolButton {
                                    icon.name: "edit-delete"
                                    enabled: weatherController.savedLocations.count > 1
                                    onClicked: weatherController.removeLocation(index)
                                    PlasmaComponents.ToolTip.delay: Kirigami.Units.toolTipDelay
                                    PlasmaComponents.ToolTip.visible: hovered && !pressed
                                    PlasmaComponents.ToolTip.text: "Remove city"
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
