import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12

// One numeric setting, bound to kbdSettings[key]. Writes while dragging so
// the keyboard preview follows the finger.
ColumnLayout {
    id: root
    property string key
    property string text
    property real from: 0
    property real to: 1
    property real stepSize: 0.01
    property var format: function (v) { return Math.round(v * 100) + " %" }
    readonly property real value: { kbdSettings.revision; return Number(kbdSettings.get(key)) }

    Layout.fillWidth: true
    spacing: 0

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 8
        Label { text: root.text; Layout.fillWidth: true; wrapMode: Text.Wrap }
        Label { text: root.format(slider.value); opacity: 0.7 }
    }
    Slider {
        id: slider
        Layout.fillWidth: true
        from: root.from
        to: root.to
        stepSize: root.stepSize
        value: root.value
        onMoved: kbdSettings.set(root.key, value)
    }
}
