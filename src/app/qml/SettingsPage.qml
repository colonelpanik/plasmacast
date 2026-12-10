import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

Kirigami.ScrollablePage {
    id: root

    required property WeatherController controller

    title: "Settings & Data Providers"

    Kirigami.FormLayout {
        width: parent.width

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: true
            type: Kirigami.MessageType.Positive
            text: "Free mode auto-selects the best keyless official source for your city (EUMETSAT Europe/Africa, IEM/NOAA NEXRAD for US, MSC GeoMet for Canada, Open-Meteo for forecasts). You can optionally add an OpenWeatherMap API key below and choose OpenWeatherMap as your forecast provider or radar layer."
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: "General & Refresh"
        }

        QQC2.ComboBox {
            Kirigami.FormData.label: "Unit system:"
            textRole: "label"
            valueRole: "id"
            model: [
                { id: "metric", label: "Metric (°C, km/h, hPa, mm)" },
                { id: "imperial", label: "Imperial (°F, mph, inHg, in)" }
            ]
            currentIndex: controller.settings.isImperial ? 1 : 0
            onActivated: controller.settings.unitSystem = currentValue
        }

        QQC2.ComboBox {
            Kirigami.FormData.label: "Clock format:"
            textRole: "label"
            valueRole: "id"
            model: [
                { id: "24h", label: "24-hour (15:00)" },
                { id: "12h", label: "12-hour (3:00 PM)" }
            ]
            currentIndex: controller.settings.use12HourClock ? 1 : 0
            onActivated: controller.settings.use12HourClock = (currentValue === "12h")
        }

        QQC2.SpinBox {
            Kirigami.FormData.label: "Auto-refresh interval (min):"
            from: 5
            to: 120
            stepSize: 5
            editable: true
            value: controller.settings.refreshIntervalMinutes
            onValueModified: controller.settings.refreshIntervalMinutes = value
        }

        QQC2.Label {
            text: "Automatically refreshes forecasts, radar, and open map layers every "
                  + controller.settings.refreshIntervalMinutes + " min (default 30 min, minimum 5 min)."
            font.pointSize: Kirigami.Theme.smallFont.pointSize
            opacity: 0.72
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        QQC2.CheckBox {
            Kirigami.FormData.label: "Severe weather alerts:"
            text: "Show Plasma desktop notifications for Severe & Extreme alerts"
            checked: controller.settings.notificationsEnabled
            onToggled: controller.settings.notificationsEnabled = checked
        }

        QQC2.ComboBox {
            Kirigami.FormData.label: "Map basemap style:"
            textRole: "label"
            valueRole: "id"
            model: [
                { id: "auto", label: "Auto (Follow Plasma Dark/Light Theme)" },
                { id: "dark", label: "Esri Dark Gray Canvas (Free)" },
                { id: "light", label: "Esri World Street Map (Free)" },
                { id: "osm", label: "OpenStreetMap Standard (Free)" },
                { id: "satellite", label: "Esri Satellite Imagery (Free)" }
            ]
            currentIndex: {
                const list = ["auto", "dark", "light", "osm", "satellite"]
                const idx = list.indexOf(controller.settings.mapTheme)
                return idx >= 0 ? idx : 0
            }
            onActivated: controller.settings.mapTheme = currentValue
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: "Weather & Radar Providers"
        }

        QQC2.ComboBox {
            Kirigami.FormData.label: "Weather forecast provider:"
            textRole: "label"
            valueRole: "id"
            model: [
                { id: "open-meteo", label: "Open-Meteo (Free, No Key Required)" },
                { id: "openweathermap", label: "OpenWeatherMap (Requires API Key)" }
            ]
            currentIndex: controller.settings.weatherProvider === "openweathermap" ? 1 : 0
            onActivated: controller.settings.weatherProvider = currentValue
        }

        QQC2.ComboBox {
            Kirigami.FormData.label: "Default radar source:"
            textRole: "label"
            valueRole: "id"
            model: [
                { id: "auto", label: "Auto (Best Free for City, or API Key if set)" },
                { id: "eumetsat_rain", label: "EUMETSAT Europe/Africa Rain (Free, 10m)" },
                { id: "dwd_eu", label: "DWD Europe Radar (Free, 10m)" },
                { id: "nexrad", label: "IEM / NOAA NEXRAD (US HD, Free, 5m)" },
                { id: "geomet_ca", label: "MSC GeoMet Radar (Canada 1km, Free, 6m)" },
                { id: "rainviewer", label: "RainViewer (Global Free, rate-limited)" },
                { id: "owm", label: "OpenWeatherMap Weather Map Layers (API Key)" }
            ]
            currentIndex: {
                const ids = ["auto", "eumetsat_rain", "dwd_eu", "nexrad", "geomet_ca", "rainviewer", "owm"]
                const idx = ids.indexOf(controller.settings.radarSource)
                return idx >= 0 ? idx : 0
            }
            onActivated: controller.settings.radarSource = currentValue
        }

        QQC2.CheckBox {
            Kirigami.FormData.label: "OpenWeatherMap map overlays:"
            text: "Use OpenWeatherMap tiles for Temperature, Clouds, Pressure & Rain maps (single live frame; requires API key)"
            enabled: controller.hasOwmApiKey
            checked: controller.settings.useOwmMapOverlays
            onToggled: controller.settings.useOwmMapOverlays = checked
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: "Optional API Keys (Secure KWallet Storage)"
        }

        RowLayout {
            Kirigami.FormData.label: "OpenWeatherMap API Key:"
            spacing: Kirigami.Units.smallSpacing

            QQC2.TextField {
                id: owmKeyInput
                Layout.preferredWidth: 220
                echoMode: TextInput.Password
                placeholderText: "Optional — unlocks OWM forecasts & map tiles"
                text: controller.secrets.openWeatherMapApiKey
            }

            QQC2.Button {
                text: "Save"
                icon.name: "document-save"
                onClicked: controller.secrets.saveOpenWeatherMapApiKey(owmKeyInput.text)
            }

            QQC2.Button {
                text: "Test Key"
                icon.name: "network-connect"
                onClicked: controller.testOpenWeatherMapKey(owmKeyInput.text)
            }
        }

        QQC2.Label {
            visible: controller.owmKeyTestMessage !== ""
            text: controller.owmKeyTestMessage
            color: controller.owmKeyTestOk
                ? Kirigami.Theme.positiveTextColor
                : Kirigami.Theme.negativeTextColor
            font.pointSize: Kirigami.Theme.smallFont.pointSize
        }

        RowLayout {
            Kirigami.FormData.label: "Open-Meteo Commercial Key:"
            spacing: Kirigami.Units.smallSpacing

            QQC2.TextField {
                id: omKeyInput
                Layout.preferredWidth: 220
                echoMode: TextInput.Password
                placeholderText: "Optional — leave blank for free non-commercial tier"
                text: controller.secrets.openMeteoApiKey
            }

            QQC2.Button {
                text: "Save"
                icon.name: "document-save"
                onClicked: controller.secrets.saveOpenMeteoApiKey(omKeyInput.text)
            }
        }

        QQC2.Label {
            text: controller.secrets.statusMessage
            font.pointSize: Kirigami.Theme.smallFont.pointSize
            opacity: 0.72
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: "Storage & Cache"
        }

        QQC2.Button {
            Kirigami.FormData.label: "Map & API disk cache:"
            text: "Clear Cached Tiles & Forecasts"
            icon.name: "edit-clear-all"
            onClicked: {
                controller.clearCaches()
                cacheClearedNote.visible = true
            }
        }

        QQC2.Label {
            id: cacheClearedNote
            visible: false
            text: "Cache cleared."
            color: Kirigami.Theme.positiveTextColor
            font.pointSize: Kirigami.Theme.smallFont.pointSize
        }
    }
}
