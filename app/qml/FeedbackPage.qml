import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12
import "components"

SettingsPage {
    title: qsTr("Sound & vibration")

    SettingSwitch { key: "feedback/sound"; text: qsTr("Key sound") }
    SettingSwitch { key: "feedback/haptics"; text: qsTr("Vibrate on key press") }
    SettingSwitch { key: "feedback/keyPreview"; text: qsTr("Key preview"); description: qsTr("Show the pressed character above your finger") }
}
