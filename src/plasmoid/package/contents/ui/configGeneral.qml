import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kcmutils as KCM
import org.colonelpanik.plasmacast.core

KCM.SimpleKCM {
    id: root

    property alias cfg_compactDisplayMode: displayModeCombo.currentValue
    property alias cfg_defaultTab: defaultTabCombo.currentIndex
    property alias cfg_showAlertDot: alertDotCheck.checked
    property alias cfg_showAqiInPanel: aqiPanelCheck.checked
    property alias cfg_useSymbolicIcon: symbolicIconCheck.checked
    property alias cfg_desktopTransparentBackground: desktopGlassCheck.checked

    WeatherController {
        id: controller
        autoFetch: false
    }

    Kirigami.FormLayout {
        QQC2.ComboBox {
            id: displayModeCombo
            Kirigami.FormData.label: "Panel display:"
            textRole: "label"
            valueRole: "id"
            model: [
                { id: "icon_temp", label: "Icon + Temperature" },
                { id: "icon_temp_city", label: "Icon + Temperature + City" },
                { id: "icon_only", label: "Icon only" }
            ]
        }

        QQC2.ComboBox {
            id: defaultTabCombo
            Kirigami.FormData.label: "Default popup tab:"
            model: ["Overview", "Radar", "Cities"]
        }

        QQC2.CheckBox {
            id: alertDotCheck
            Kirigami.FormData.label: "Panel extras:"
            text: "Show severe weather alert dot on panel icon"
        }

        QQC2.CheckBox {
            id: aqiPanelCheck
            text: "Show compact US AQI badge in panel"
        }

        QQC2.CheckBox {
            id: symbolicIconCheck
            text: "Use monochrome symbolic weather icon in panel"
        }

        QQC2.CheckBox {
            id: desktopGlassCheck
            Kirigami.FormData.label: "Desktop widget mode:"
            text: "Use frameless translucent card when placed on desktop wallpaper"
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: "Shared Weather Preferences"
        }

        QQC2.ComboBox {
            Kirigami.FormData.label: "Units:"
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
            Kirigami.FormData.label: "Refresh interval (minutes):"
            from: 5
            to: 120
            stepSize: 5
            editable: true
            value: controller.settings.refreshIntervalMinutes
            onValueModified: controller.settings.refreshIntervalMinutes = value
        }

        QQC2.ComboBox {
            Kirigami.FormData.label: "Map basemap theme:"
            textRole: "label"
            valueRole: "id"
            model: [
                { id: "auto", label: "Auto (Follow Plasma Theme)" },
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
    }
}
