import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12
import "components"

SettingsPage {
    id: page
    title: qsTr("Languages")

    readonly property var enabledLangs: { kbdSettings.revision; return kbdSettings.get("languages/enabled") }
    readonly property string activeLang: { kbdSettings.revision; return kbdSettings.get("languages/active") }

    function setEnabled(id, on) {
        var l = enabledLangs.slice()
        var i = l.indexOf(id)
        if (on && i < 0) l.push(id)
        if (!on && i >= 0) {
            if (l.length === 1) return // keep at least one language
            l.splice(i, 1)
        }
        kbdSettings.set("languages/enabled", l)
        if (!on && activeLang === id) kbdSettings.set("languages/active", l[0])
    }

    InfoLabel {
        text: qsTr("Switch between enabled languages with the globe key.")
    }

    Repeater {
        model: packManager.installed
        delegate: Frame {
            Layout.fillWidth: true
            Layout.topMargin: 6
            readonly property bool isEnabled: page.enabledLangs.indexOf(modelData.id) >= 0
            readonly property string chosenLayout: { kbdSettings.revision; return kbdSettings.layoutFor(modelData.id) || modelData.defaultLayout }

            ColumnLayout {
                anchors.fill: parent
                spacing: 4
                RowLayout {
                    Layout.fillWidth: true
                    CheckBox {
                        checked: isEnabled
                        onToggled: page.setEnabled(modelData.id, checked)
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Label { text: modelData.nativeName || modelData.name; font.pixelSize: 17; Layout.fillWidth: true; elide: Text.ElideRight }
                        Label {
                            text: modelData.name + (modelData.builtin ? qsTr(" · built in") : qsTr(" · version %1").arg(modelData.version))
                                  + (modelData.hasDictionary ? "" : qsTr(" · no dictionary"))
                            opacity: 0.65; font.pixelSize: 13
                            Layout.fillWidth: true; elide: Text.ElideRight
                        }
                    }
                    RadioButton {
                        visible: isEnabled && page.enabledLangs.length > 1
                        checked: page.activeLang === modelData.id
                        onClicked: kbdSettings.set("languages/active", modelData.id)
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Current language")
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: modelData.layouts.length > 1
                    Label { text: qsTr("Layout"); Layout.leftMargin: 8 }
                    ComboBox {
                        Layout.fillWidth: true
                        model: modelData.layouts
                        textRole: "name"
                        currentIndex: {
                            for (var i = 0; i < modelData.layouts.length; ++i)
                                if (modelData.layouts[i].id === chosenLayout) return i
                            return 0
                        }
                        onActivated: kbdSettings.setLayoutFor(modelData.id, modelData.layouts[index].id)
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Button {
                        flat: true
                        text: qsTr("License")
                        onClicked: {
                            licenseDialog.title = modelData.nativeName || modelData.name
                            var t = modelData.license + "\n"
                            for (var i = 0; i < modelData.sources.length; ++i) {
                                var s = modelData.sources[i]
                                t += "\n• " + s.name + "\n  " + s.license + "\n  " + s.url
                                if (s.attribution) t += "\n  " + s.attribution
                            }
                            licenseDialog.text = t
                            licenseDialog.open()
                        }
                    }
                    Item { Layout.fillWidth: true }
                    Button {
                        flat: true
                        visible: !modelData.builtin
                        text: qsTr("Remove")
                        onClicked: packManager.uninstall(modelData.id)
                    }
                }
            }
        }
    }

    Button {
        Layout.topMargin: 12
        Layout.fillWidth: true
        highlighted: true
        text: qsTr("Download more languages")
        onClicked: window.push("PackStorePage.qml")
    }

    Dialog {
        id: licenseDialog
        property alias text: licenseText.text
        parent: Overlay.overlay
        modal: true
        standardButtons: Dialog.Close
        width: parent.width - 32
        height: Math.min(implicitHeight, parent.height - 64)
        x: 16
        y: 32
        ScrollView {
            anchors.fill: parent
            clip: true
            Label {
                id: licenseText
                width: licenseDialog.availableWidth
                wrapMode: Text.Wrap
                font.pixelSize: 13
                textFormat: Text.PlainText
            }
        }
    }
}
