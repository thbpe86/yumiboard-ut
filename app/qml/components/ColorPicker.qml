import QtQuick 2.15
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12

// HSV + alpha colour picker with a hex field and a small palette.
// open(initialColor, callback): callback(colorString "#aarrggbb") on accept;
// `changed(value)` fires while editing for live previews.
Dialog {
    id: dlg
    property real hue: 0
    property real sat: 0
    property real val: 1
    property real alpha: 1
    property var callback: null
    // Height of the on-screen keyboard, so the hex field stays above it.
    property real keyboardHeight: 0
    readonly property color current: Qt.hsva(hue, sat, val, alpha)
    signal changed(string value)

    modal: true
    standardButtons: Dialog.Ok | Dialog.Cancel
    width: Math.min(parent ? parent.width - 32 : 360, 420)
    x: parent ? (parent.width - width) / 2 : 0
    y: parent ? Math.max(16, Math.min((parent.height - height) / 2, parent.height - keyboardHeight - height - 8)) : 0

    function argb(c) {
        function hex2(v) { var s = Math.round(v * 255).toString(16); return s.length < 2 ? "0" + s : s }
        return "#" + hex2(c.a) + hex2(c.r) + hex2(c.g) + hex2(c.b)
    }
    function setFrom(c) {
        // Qt.color() is Qt 6 only; lighter(c, 1.0) turns a colour string
        // into a color value (alpha kept) on Qt 5.15.
        var col = Qt.lighter(c, 1.0)
        // hsvHue is -1 for greys: keep the current hue then.
        if (col.hsvHue >= 0) hue = col.hsvHue
        sat = col.hsvSaturation
        val = col.hsvValue
        alpha = col.a
    }
    function openWith(initial, cb) {
        callback = cb
        setFrom(initial)
        hexField.text = argb(current)
        open()
    }

    onCurrentChanged: {
        if (!hexField.activeFocus) hexField.text = argb(current)
        if (visible) changed(argb(current))
    }
    onAccepted: if (callback) callback(argb(current))

    contentItem: ColumnLayout {
        spacing: 8

        // saturation/value square
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 150
            Rectangle {
                id: sv
                anchors.fill: parent
                radius: 4
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "white" }
                    GradientStop { position: 1; color: Qt.hsva(dlg.hue, 1, 1, 1) }
                }
                Rectangle {
                    anchors.fill: parent
                    radius: 4
                    gradient: Gradient {
                        GradientStop { position: 0; color: "transparent" }
                        GradientStop { position: 1; color: "black" }
                    }
                }
                Rectangle {
                    width: 18; height: 18; radius: 9
                    color: "transparent"
                    border.width: 2
                    border.color: dlg.val > 0.5 ? "black" : "white"
                    x: dlg.sat * sv.width - width / 2
                    y: (1 - dlg.val) * sv.height - height / 2
                }
                MouseArea {
                    anchors.fill: parent
                    preventStealing: true
                    function pick(m) {
                        dlg.sat = Math.max(0, Math.min(1, m.x / width))
                        dlg.val = 1 - Math.max(0, Math.min(1, m.y / height))
                    }
                    onPressed: pick(mouse)
                    onPositionChanged: pick(mouse)
                }
            }
        }

        // hue strip
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 24
            radius: 4
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "#ff0000" }
                GradientStop { position: 0.17; color: "#ffff00" }
                GradientStop { position: 0.33; color: "#00ff00" }
                GradientStop { position: 0.5; color: "#00ffff" }
                GradientStop { position: 0.67; color: "#0000ff" }
                GradientStop { position: 0.83; color: "#ff00ff" }
                GradientStop { position: 1.0; color: "#ff0000" }
            }
            Rectangle {
                width: 6; height: parent.height + 6; y: -3; radius: 3
                x: dlg.hue * parent.width - width / 2
                color: "white"; border.color: "black"
            }
            MouseArea {
                anchors.fill: parent
                preventStealing: true
                onPressed: dlg.hue = Math.max(0, Math.min(0.999, mouse.x / width))
                onPositionChanged: dlg.hue = Math.max(0, Math.min(0.999, mouse.x / width))
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Label { text: qsTr("Opacity") }
            Slider {
                Layout.fillWidth: true
                from: 0; to: 1; value: dlg.alpha
                onMoved: dlg.alpha = value
            }
        }

        RowLayout {
            Layout.fillWidth: true
            // checkerboard behind the swatch so transparency is visible
            Item {
                Layout.preferredWidth: 44
                Layout.preferredHeight: 32
                Grid {
                    anchors.fill: parent
                    columns: 6
                    clip: true
                    Repeater {
                        model: 24
                        Rectangle { width: 8; height: 8; color: (index + Math.floor(index / 6)) % 2 ? "#ccc" : "#fff" }
                    }
                }
                Rectangle { anchors.fill: parent; color: dlg.current; border.color: "#888"; radius: 2 }
            }
            TextField {
                id: hexField
                Layout.fillWidth: true
                inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                validator: RegularExpressionValidator { regularExpression: /#?([0-9a-fA-F]{6}|[0-9a-fA-F]{8})/ }
                onTextEdited: if (acceptableInput) dlg.setFrom(text.charAt(0) === "#" ? text : "#" + text)
            }
        }

        Flow {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: ["#ffffffff", "#ffe6e6e6", "#ffb0b0b0", "#ff5d5d5d", "#ff262626", "#ff000000",
                        "#ffe95420", "#ffc7162b", "#fff99b0f", "#ff0e8420", "#ff19b6ee", "#ff335280",
                        "#ff762572", "#ff2aa198", "#ff268bd2", "#ffd33682", "#00000000", "#40000000"]
                Rectangle {
                    width: 28; height: 28; radius: 14
                    color: modelData
                    border.color: "#888"
                    MouseArea { anchors.fill: parent; onClicked: dlg.setFrom(modelData) }
                }
            }
        }
    }
}
