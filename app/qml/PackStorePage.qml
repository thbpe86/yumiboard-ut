import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12
import "components"

SettingsPage {
    id: page
    title: qsTr("Download languages")

    Component.onCompleted: if (packManager.indexUrl.length > 0 && packManager.available.length === 0) packManager.refresh()

    Connections {
        target: packManager
        function onPackInstalled(id) {
            // Enable a freshly downloaded language right away.
            var l = kbdSettings.get("languages/enabled").slice()
            if (l.indexOf(id) < 0) {
                l.push(id)
                kbdSettings.set("languages/enabled", l)
            }
        }
    }

    InfoLabel {
        text: qsTr("Language packs contain a keyboard layout and a word list. They are built from "
                   + "FlorisBoard layouts (Apache-2.0) and the HeliBoard/AOSP word lists; each pack lists its sources and license.")
    }

    RowLayout {
        Layout.fillWidth: true
        TextField {
            id: urlField
            Layout.fillWidth: true
            placeholderText: qsTr("https://…/index.json")
            text: packManager.indexUrl
            inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
            onAccepted: { packManager.indexUrl = text; packManager.refresh() }
        }
        Button {
            text: qsTr("Refresh")
            enabled: !packManager.busy
            onClicked: { packManager.indexUrl = urlField.text; packManager.refresh() }
        }
    }

    Label {
        Layout.fillWidth: true
        visible: packManager.error.length > 0
        text: packManager.error
        color: "#c7162b"
        wrapMode: Text.Wrap
    }
    BusyIndicator {
        Layout.alignment: Qt.AlignHCenter
        visible: packManager.busy && packManager.installingId.length === 0
        running: visible
    }

    Repeater {
        model: packManager.available
        delegate: ItemDelegate {
            Layout.fillWidth: true
            readonly property bool installing: packManager.installingId === modelData.id
            contentItem: ColumnLayout {
                spacing: 2
                RowLayout {
                    Layout.fillWidth: true
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Label {
                            Layout.fillWidth: true
                            text: (modelData.nativeName || modelData.name)
                            font.pixelSize: 17
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            text: modelData.name + " · " + (modelData.downloadSize / 1048576).toFixed(1) + " MB"
                            opacity: 0.65
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                    }
                    Button {
                        visible: !installing
                        enabled: !packManager.busy && (!modelData.installed || modelData.updatable)
                        text: modelData.updatable ? qsTr("Update")
                              : modelData.installed ? qsTr("Installed") : qsTr("Install")
                        highlighted: !modelData.installed || modelData.updatable
                        onClicked: packManager.install(modelData.id)
                    }
                    Button {
                        visible: installing
                        text: qsTr("Cancel")
                        onClicked: packManager.cancel()
                    }
                }
                ProgressBar {
                    Layout.fillWidth: true
                    visible: installing
                    value: packManager.progress
                }
                Label {
                    Layout.fillWidth: true
                    text: modelData.license
                    wrapMode: Text.Wrap
                    font.pixelSize: 12
                    opacity: 0.55
                }
            }
        }
    }
}
