import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12
import "components"

SettingsPage {
    id: page
    title: qsTr("Layout & size")
    reservedBottom: preview.height

    readonly property string alignment: { kbdSettings.revision; return kbdSettings.get("layout/alignment") }

    SectionHeader { text: qsTr("Keys") }
    SettingSwitch { key: "layout/numberRow"; text: qsTr("Number row"); description: qsTr("Portrait only; landscape always hides it. When off, long-press the top letter row for digits") }
    SettingSwitch { key: "layout/tabKey"; text: qsTr("Tab key") }
    SettingSwitch { key: "layout/enterKey"; text: qsTr("Enter key") }
    SettingSwitch { key: "layout/symbolsKey"; text: qsTr("Symbols key"); description: qsTr("When off, long-press keys for symbols") }
    SettingSwitch { key: "layout/keyHints"; text: qsTr("Long-press hints"); description: qsTr("Small characters in key corners") }

    SectionHeader { text: qsTr("Size (portrait)") }
    SettingSlider { key: "layout/heightPortrait"; text: qsTr("Height"); from: 0.15; to: 0.75 }
    SettingSlider { key: "layout/widthPortrait"; text: qsTr("Width"); from: 0.4; to: 1.0 }

    SectionHeader { text: qsTr("Rounded screen corners") }
    SettingSlider {
        key: "layout/bottomPadding"; text: qsTr("Bottom padding")
        from: 0; to: 60; stepSize: 1
        format: function (v) { return Math.round(v) + " dp" }
    }
    InfoLabel { text: qsTr("Empty space under the bottom row, so keys stay clear of rounded screen corners.") }

    SectionHeader { text: qsTr("Size (landscape)") }
    SettingSlider { key: "layout/heightLandscape"; text: qsTr("Height"); from: 0.15; to: 0.75 }
    SettingSlider { key: "layout/widthLandscape"; text: qsTr("Width"); from: 0.4; to: 1.0 }

    SectionHeader { text: qsTr("Position when narrower than the screen") }
    RowLayout {
        Layout.fillWidth: true
        Repeater {
            model: [{ v: "left", t: qsTr("Left") }, { v: "center", t: qsTr("Center") }, { v: "right", t: qsTr("Right") }]
            RadioButton {
                text: modelData.t
                checked: page.alignment === modelData.v
                onClicked: kbdSettings.set("layout/alignment", modelData.v)
            }
        }
    }
    InfoLabel { text: qsTr("Tip: you can also resize the keyboard directly — long-press the comma key and choose the resize icon.") }
    Button {
        text: qsTr("Reset sizes")
        onClicked: {
            var keys = ["layout/heightPortrait", "layout/heightLandscape", "layout/widthPortrait",
                        "layout/widthLandscape", "layout/alignment", "layout/bottomPadding"]
            for (var i = 0; i < keys.length; ++i) kbdSettings.reset(keys[i])
        }
    }

    KeyboardPreview {
        id: preview
        parent: page
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: implicitHeight
    }
}
