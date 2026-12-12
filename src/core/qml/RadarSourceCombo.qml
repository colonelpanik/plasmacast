import QtQuick
import QtQuick.Controls as QQC2
import org.colonelpanik.plasmacast.core

QQC2.ComboBox {
    id: root

    required property WeatherController controller
    // "activeCity" updates the per-city radar choice; "global" updates settings.radarSource
    property string mode: "activeCity"

    textRole: "label"
    valueRole: "id"
    model: controller ? controller.radarSourceModel : []

    currentIndex: {
        if (!controller) return 0
        const src = mode === "global"
            ? (controller.settings ? controller.settings.radarSource : "auto")
            : controller.activeCityRadarChoice
        const list = controller.radarSourceModel || []
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === src) return i
        }
        return 0
    }

    onActivated: {
        if (!controller) return
        if (mode === "global") {
            if (controller.settings) {
                controller.settings.radarSource = currentValue
            }
        } else {
            controller.setRadarSourceForActiveCity(currentValue)
        }
    }
}
