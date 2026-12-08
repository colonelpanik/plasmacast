import QtQuick
import org.kde.plasma.configuration

ConfigModel {
    ConfigCategory {
        name: "General"
        icon: "configure"
        source: "configGeneral.qml"
    }
    ConfigCategory {
        name: "Providers & API Keys"
        icon: "network-workgroup"
        source: "configProviders.qml"
    }
}
