import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12
import "components"

SettingsPage {
    id: page
    title: qsTr("Setup")

    Component.onCompleted: setupHelper.refresh()

    SectionHeader { text: qsTr("Status") }
    RowLayout {
        Layout.fillWidth: true
        Label { text: setupHelper.linked ? "✔" : "✘"; color: setupHelper.linked ? "#0e8420" : "#c7162b"; font.pixelSize: 18 }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: setupHelper.linked ? qsTr("Installed in the system keyboard directory")
                                     : qsTr("Not installed in the system keyboard directory")
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Label { text: setupHelper.active ? "✔" : "✘"; color: setupHelper.active ? "#0e8420" : "#c7162b"; font.pixelSize: 18 }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: setupHelper.active ? qsTr("Selected as the on-screen keyboard")
                                     : qsTr("Not selected as the on-screen keyboard")
        }
    }

    SectionHeader { text: qsTr("1. Install") }
    InfoLabel {
        text: qsTr("Ubuntu Touch only loads keyboards from the read-only system partition. "
                   + "Installing creates one link there to this app's keyboard. It needs your "
                   + "device password (developer mode must be enabled). A system update removes "
                   + "the link; install again afterwards.")
    }
    RowLayout {
        Layout.fillWidth: true
        TextField {
            id: password
            Layout.fillWidth: true
            echoMode: TextInput.Password
            placeholderText: qsTr("Device password")
            inputMethodHints: Qt.ImhHiddenText | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
            enabled: !setupHelper.busy
        }
        Button {
            text: setupHelper.linked ? qsTr("Reinstall") : qsTr("Install")
            enabled: !setupHelper.busy && password.text.length > 0
            highlighted: !setupHelper.linked
            onClicked: { setupHelper.install(password.text); password.text = "" }
        }
    }
    BusyIndicator { visible: setupHelper.busy; running: visible; Layout.alignment: Qt.AlignHCenter }
    Label {
        Layout.fillWidth: true
        visible: setupHelper.output.length > 0
        text: setupHelper.output
        wrapMode: Text.Wrap
        font.family: "monospace"
        font.pixelSize: 12
    }
    InfoLabel { text: qsTr("Or run this in the Terminal app:") }
    TextArea {
        Layout.fillWidth: true
        readOnly: true
        selectByMouse: true
        wrapMode: TextEdit.WrapAnywhere
        text: setupHelper.terminalCommand
        font.family: "monospace"
        font.pixelSize: 12
    }

    SectionHeader { text: qsTr("2. Activate") }
    InfoLabel {
        text: qsTr("Makes YumiBoard the on-screen keyboard. The keyboard service restarts, "
                   + "so the keyboard may disappear for a moment.")
    }
    RowLayout {
        Layout.fillWidth: true
        Button {
            text: qsTr("Activate")
            highlighted: setupHelper.linked && !setupHelper.active
            enabled: setupHelper.linked && !setupHelper.active
            onClicked: setupHelper.activate()
        }
        Button {
            text: qsTr("Use the default keyboard")
            enabled: setupHelper.active
            onClicked: setupHelper.deactivate()
        }
    }

    SectionHeader { text: qsTr("3. Try it") }
    TextField {
        Layout.fillWidth: true
        placeholderText: qsTr("Type or swipe here")
    }

    SectionHeader { text: qsTr("Remove") }
    InfoLabel { text: qsTr("Before uninstalling the app, switch back to the default keyboard and remove the system link.") }
    Button {
        text: qsTr("Remove system link")
        enabled: setupHelper.linked && !setupHelper.busy && password.text.length > 0
        onClicked: { setupHelper.uninstall(password.text); password.text = "" }
    }
    InfoLabel {
        font.pixelSize: 12
        text: qsTr("Plugin: %1\nSystem directory: %2\nKeyboard selection: %3")
              .arg(setupHelper.pluginPath).arg(setupHelper.pluginDir).arg(setupHelper.maliitConfigFile)
    }
}
