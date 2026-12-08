import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kcmutils as KCM
import org.colonelpanik.plasmacast.core

KCM.SimpleKCM {
    id: root

    WeatherController {
        id: controller
    }

    Kirigami.FormLayout {
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: true
            type: Kirigami.MessageType.Information
            text: "Open-Meteo, RainViewer, and IEM NEXRAD are 100% free and require no API key. Provide an OpenWeatherMap key only if you want OWM forecasts or extra OWM map layers."
        }

        QQC2.ComboBox {
            Kirigami.FormData.label: "Weather provider:"
            textRole: "label"
            valueRole: "id"
            model: [
                { id: "open-meteo", label: "Open-Meteo (Free, No Key)" },
                { id: "openweathermap", label: "OpenWeatherMap (API Key)" }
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
                { id: "eumetsat_rain", label: "EUMETSAT Europe/Africa Rain (Free)" },
                { id: "dwd_eu", label: "DWD Europe Radar (Free)" },
                { id: "nexrad", label: "IEM / NOAA NEXRAD (US HD, Free)" },
                { id: "geomet_ca", label: "MSC GeoMet Radar (Canada 1km, Free)" },
                { id: "rainviewer", label: "RainViewer (Global, Free)" },
                { id: "owm", label: "OpenWeatherMap Map Tiles (Key)" }
            ]
            currentIndex: {
                const ids = ["auto", "eumetsat_rain", "dwd_eu", "nexrad", "geomet_ca", "rainviewer", "owm"]
                const idx = ids.indexOf(controller.settings.radarSource)
                return idx >= 0 ? idx : 0
            }
            onActivated: controller.settings.radarSource = currentValue
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: "Optional API Keys"
        }

        RowLayout {
            Kirigami.FormData.label: "OpenWeatherMap API Key:"
            spacing: Kirigami.Units.smallSpacing

            QQC2.TextField {
                id: owmKeyField
                Layout.preferredWidth: 220
                echoMode: TextInput.Password
                placeholderText: "Optional OWM API key"
                text: controller.secrets.openWeatherMapApiKey
            }

            QQC2.Button {
                text: "Save"
                onClicked: controller.secrets.saveOpenWeatherMapApiKey(owmKeyField.text)
            }

            QQC2.Button {
                text: "Test"
                onClicked: controller.testOpenWeatherMapKey(owmKeyField.text)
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

        QQC2.Label {
            text: controller.secrets.statusMessage
            opacity: 0.7
            font.pointSize: Kirigami.Theme.smallFont.pointSize
        }
    }
}
