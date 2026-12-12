import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kcmutils as KCM
import org.colonelpanik.plasmacast.core

KCM.SimpleKCM {
    id: root

    WeatherController {
        id: weatherController
        autoFetch: false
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
            currentIndex: weatherController.settings.weatherProvider === "openweathermap" ? 1 : 0
            onActivated: weatherController.settings.weatherProvider = currentValue
        }

        RadarSourceCombo {
            Kirigami.FormData.label: "Default radar source:"
            controller: weatherController
            mode: "global"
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
                text: weatherController.secrets.openWeatherMapApiKey
            }

            QQC2.Button {
                text: "Save"
                onClicked: weatherController.secrets.saveOpenWeatherMapApiKey(owmKeyField.text)
            }

            QQC2.Button {
                text: "Test"
                onClicked: weatherController.testOpenWeatherMapKey(owmKeyField.text)
            }
        }

        QQC2.Label {
            visible: weatherController.owmKeyTestMessage !== ""
            text: weatherController.owmKeyTestMessage
            color: weatherController.owmKeyTestOk
                ? Kirigami.Theme.positiveTextColor
                : Kirigami.Theme.negativeTextColor
            font.pointSize: Kirigami.Theme.smallFont.pointSize
        }

        QQC2.Label {
            text: weatherController.secrets.statusMessage
            opacity: 0.7
            font.pointSize: Kirigami.Theme.smallFont.pointSize
        }
    }
}
