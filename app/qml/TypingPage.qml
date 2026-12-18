import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12
import "components"

SettingsPage {
    id: page
    title: qsTr("Typing")

    readonly property int autocorrect: { kbdSettings.revision; return kbdSettings.get("typing/autocorrect") }

    SectionHeader { text: qsTr("Swipe typing") }
    SettingSwitch { key: "typing/swipe"; text: qsTr("Swipe typing"); description: qsTr("Slide across the letters of a word") }
    SettingSwitch { key: "typing/swipeTrail"; text: qsTr("Show swipe trail") }

    SectionHeader { text: qsTr("Suggestions & correction") }
    SettingSwitch { key: "typing/suggestions"; text: qsTr("Suggestion bar") }
    RowLayout {
        Layout.fillWidth: true
        Label { text: qsTr("Number of suggestions"); Layout.fillWidth: true }
        SpinBox {
            from: 1; to: 5
            value: { kbdSettings.revision; return kbdSettings.get("typing/suggestionCount") }
            onValueModified: kbdSettings.set("typing/suggestionCount", value)
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Label { text: qsTr("Autocorrect"); Layout.fillWidth: true }
        ComboBox {
            model: [qsTr("Off"), qsTr("Normal"), qsTr("Aggressive")]
            currentIndex: page.autocorrect
            onActivated: kbdSettings.set("typing/autocorrect", index)
        }
    }
    SettingSwitch { key: "typing/learnWords"; text: qsTr("Learn new words"); description: qsTr("Words you type often are added to your personal dictionary (stored only on this phone)") }

    SectionHeader { text: qsTr("Convenience") }
    SettingSwitch { key: "typing/autoCaps"; text: qsTr("Auto-capitalization") }
    SettingSwitch { key: "typing/doubleSpacePeriod"; text: qsTr("Double-space inserts a period") }
    SettingSwitch {
        key: "typing/backspaceWords"; text: qsTr("Hold backspace to delete words")
        description: qsTr("After holding backspace for 0.8 s, whole words are deleted")
    }
    SettingSlider {
        key: "typing/longPressMs"; text: qsTr("Long-press delay")
        from: 150; to: 800; stepSize: 10
        format: function (v) { return Math.round(v) + " ms" }
    }

    SectionHeader { text: qsTr("Try it") }
    TextArea {
        Layout.fillWidth: true
        Layout.preferredHeight: 100
        placeholderText: qsTr("Type or swipe here")
        wrapMode: TextEdit.Wrap
    }
}
