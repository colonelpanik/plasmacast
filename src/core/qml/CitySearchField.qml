import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

ColumnLayout {
    id: root

    required property WeatherController controller
    property string placeholderText: "Search any city worldwide..."
    signal locationAdded()

    function selectSearchResult(idx) {
        if (controller) {
            controller.addSearchResult(idx)
            searchInput.text = ""
            locationAdded()
        }
    }

    spacing: Kirigami.Units.smallSpacing

    Kirigami.SearchField {
        id: searchInput
        Layout.fillWidth: true
        placeholderText: root.placeholderText
        onTextChanged: {
            if (root.controller && root.controller.geocoding) {
                root.controller.geocoding.search(text)
            }
        }
        onAccepted: {
            if (root.controller && root.controller.geocoding) {
                root.controller.geocoding.search(text)
            }
        }
    }

    QQC2.BusyIndicator {
        Layout.alignment: Qt.AlignHCenter
        visible: root.controller && root.controller.geocoding && root.controller.geocoding.loading
        running: visible
        implicitWidth: 24
        implicitHeight: 24
    }

    QQC2.Label {
        visible: searchInput.text.trim().length >= 2
                 && root.controller && root.controller.geocoding
                 && !root.controller.geocoding.loading
                 && root.controller.geocoding.count === 0
                 && root.controller.geocoding.errorString === ""
        Layout.fillWidth: true
        opacity: 0.7
        text: "No matching cities found for \"" + searchInput.text.trim() + "\"."
        font.pointSize: Kirigami.Theme.smallFont.pointSize
    }

    QQC2.Label {
        visible: root.controller && root.controller.geocoding && root.controller.geocoding.errorString !== ""
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Kirigami.Theme.negativeTextColor
        text: root.controller && root.controller.geocoding ? root.controller.geocoding.errorString : ""
        font.pointSize: Kirigami.Theme.smallFont.pointSize
    }

    ListView {
        id: resultsList
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(contentHeight, 220)
        visible: count > 0
        clip: true
        spacing: 2
        model: root.controller ? root.controller.geocoding : null

        delegate: QQC2.ItemDelegate {
            id: resultDelegate
            required property int index
            required property string name
            required property string displayName
            required property double latitude
            required property double longitude

            width: resultsList.width
            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Icon {
                    source: "mark-location"
                    implicitWidth: 18
                    implicitHeight: 18
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: resultDelegate.displayName
                        elide: Text.ElideRight
                        font.bold: true
                    }
                    QQC2.Label {
                        text: resultDelegate.latitude.toFixed(2) + "°, " + resultDelegate.longitude.toFixed(2) + "°"
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        opacity: 0.65
                    }
                }
                Kirigami.Icon {
                    source: "list-add"
                    implicitWidth: 16
                    implicitHeight: 16
                }
            }

            onClicked: root.selectSearchResult(resultDelegate.index)
        }
    }
}
