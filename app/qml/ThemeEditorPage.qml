import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12
import "components"

// Edits a user theme with a live keyboard preview. Every field comes from
// themeStore.schema(), so new theme properties show up here automatically.
Page {
    id: page
    property string themeId
    property var values: ({})
    property string name: ""
    property bool dark: false
    property bool dirty: false
    readonly property var schema: themeStore.schema()

    title: qsTr("Edit theme")

    Component.onCompleted: {
        values = themeStore.values(themeId)
        var info = themeStore.info(themeId)
        name = info.name
        dark = info.dark
        dirty = false
    }

    function setValue(key, v) {
        var copy = Object.assign({}, values)
        copy[key] = v
        values = copy
        dirty = true
    }
    property string statusText: ""
    function save(apply) {
        var id = themeStore.save(themeId, name, dark, values)
        if (id.length === 0) {
            statusText = qsTr("Could not save the theme")
            return
        }
        themeId = id
        dirty = false
        if (apply) kbdSettings.set(dark && kbdSettings.get("theme/followSystem") ? "theme/darkId" : "theme/id", id)
        statusText = apply ? qsTr("Saved and applied") : qsTr("Saved")
    }

    KeyboardPreview {
        id: preview
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Math.min(implicitHeight, page.height * 0.42)
        themeValues: page.values
        themeDark: page.dark
    }

    ListView {
        id: list
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: preview.top
        // The keyboard covers the preview first; past that, shrink the list.
        anchors.bottomMargin: Math.max(0, keyboardSpace.keyboardHeight - preview.height)
        clip: true
        model: page.schema
        ScrollIndicator.vertical: ScrollIndicator {}

        header: ColumnLayout {
            width: list.width - 32
            x: 16
            spacing: 6
            TextField {
                Layout.fillWidth: true
                Layout.topMargin: 8
                text: page.name
                placeholderText: qsTr("Theme name")
                onTextEdited: { page.name = text; page.dirty = true }
            }
            CheckBox {
                text: qsTr("Dark theme")
                checked: page.dark
                onToggled: { page.dark = checked; page.dirty = true }
            }
            RowLayout {
                Layout.fillWidth: true
                Button { text: qsTr("Save"); enabled: page.dirty; onClicked: page.save(false) }
                Button { text: qsTr("Save and use"); highlighted: true; onClicked: page.save(true) }
                Label { text: page.statusText; Layout.fillWidth: true; elide: Text.ElideRight; opacity: 0.7 }
            }
        }

        // (ListView sections need a model with roles; the schema is a JS array.)
        delegate: Column {
            x: 16
            width: list.width - 32
            SectionHeader {
                width: parent.width
                visible: index === 0 || page.schema[index - 1].group !== modelData.group
                height: visible ? implicitHeight + 16 : 0
                verticalAlignment: Text.AlignBottom
                text: modelData.group
            }
            Loader {
                width: parent.width
                readonly property var field: modelData
                readonly property var value: page.values[modelData.key]
                sourceComponent: modelData.type === "color" ? colorRow
                               : modelData.type === "number" ? numberRow
                               : modelData.type === "bool" ? boolRow
                               : textRow
            }
        }
    }

    Component {
        id: colorRow
        ItemDelegate {
            padding: 6
            onClicked: {
                picker.editingKey = field.key
                picker.restore = value
                picker.openWith(value, function (c) { page.setValue(field.key, c) })
            }
            contentItem: RowLayout {
                Label { text: field.label; Layout.fillWidth: true; elide: Text.ElideRight }
                Rectangle {
                    width: 40; height: 26; radius: 4
                    color: value || "transparent"
                    border.color: "#888"
                }
            }
        }
    }
    Component {
        id: numberRow
        ColumnLayout {
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                Label { text: field.label; Layout.fillWidth: true }
                Label { text: Number(slider.value).toFixed(field.step < 0.1 ? 2 : 1); opacity: 0.7 }
            }
            Slider {
                id: slider
                Layout.fillWidth: true
                from: field.min; to: field.max; stepSize: field.step
                value: Number(value)
                onMoved: page.setValue(field.key, value)
            }
        }
    }
    Component {
        id: boolRow
        SwitchDelegate {
            padding: 6
            text: field.label
            checked: value === true
            onToggled: page.setValue(field.key, checked)
        }
    }
    Component {
        id: textRow
        ColumnLayout {
            spacing: 2
            Label { text: field.label + (field.type === "image" ? qsTr(" (file path, optional)") : "") }
            TextField {
                Layout.fillWidth: true
                text: value || ""
                inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                onEditingFinished: if (text !== (value || "")) page.setValue(field.key, text)
            }
        }
    }

    KeyboardSpace { id: keyboardSpace; flickable: list }

    ColorPicker {
        id: picker
        parent: Overlay.overlay
        keyboardHeight: keyboardSpace.keyboardHeight
        // Live preview while picking; Cancel restores the previous value.
        property var restore: null
        property string editingKey: ""
        function livePreview(v) {
            var copy = Object.assign({}, page.values)
            copy[editingKey] = v
            page.values = copy
        }
        onChanged: if (editingKey.length > 0) livePreview(value)
        onRejected: if (editingKey.length > 0) livePreview(restore)
        onClosed: editingKey = ""
    }
}
