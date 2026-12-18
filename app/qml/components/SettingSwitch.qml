import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12

// One boolean setting, bound to kbdSettings[key].
ItemDelegate {
    id: row
    property string key
    property string description
    readonly property bool value: { kbdSettings.revision; return kbdSettings.get(key) === true }

    Layout.fillWidth: true
    padding: 8
    leftPadding: 0
    rightPadding: 0
    onClicked: kbdSettings.set(key, !value)

    contentItem: RowLayout {
        spacing: 12
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2
            Label {
                Layout.fillWidth: true
                text: row.text
                wrapMode: Text.Wrap
            }
            Label {
                Layout.fillWidth: true
                visible: row.description.length > 0
                text: row.description
                wrapMode: Text.Wrap
                font.pixelSize: 13
                opacity: 0.65
            }
        }
        Switch {
            checked: row.value
            onToggled: kbdSettings.set(row.key, checked)
        }
    }
}
