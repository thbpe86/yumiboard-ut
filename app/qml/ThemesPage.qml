import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12
import "components"

SettingsPage {
    id: page
    title: qsTr("Themes")
    reservedBottom: preview.height

    readonly property var themes: { themeStore.revision; return themeStore.themes() }
    readonly property string currentId: { kbdSettings.revision; return kbdSettings.get("theme/id") }
    readonly property string darkId: { kbdSettings.revision; return kbdSettings.get("theme/darkId") }
    readonly property bool followSystem: { kbdSettings.revision; return kbdSettings.get("theme/followSystem") === true }
    // The preview shows the theme picked last on this page (with "follow the
    // system", picking a light theme while the system is dark would otherwise
    // change nothing visible). Empty: what the keyboard uses right now.
    property string previewId: ""
    function pick(key, id) {
        kbdSettings.set(key, id)
        previewId = id
    }

    function edit(id) {
        // Built-in themes are edited as a copy.
        if (themeStore.isBuiltin(id)) id = themeStore.duplicate(id, "")
        if (id.length > 0) window.push("ThemeEditorPage.qml", { themeId: id })
    }

    SettingSwitch {
        key: "theme/followSystem"
        text: qsTr("Follow the system's dark mode")
        description: qsTr("Use the dark theme below when the system theme is dark")
    }
    RowLayout {
        Layout.fillWidth: true
        visible: page.followSystem
        Label { text: qsTr("Dark theme"); Layout.fillWidth: true }
        ComboBox {
            Layout.preferredWidth: 200
            model: page.themes
            textRole: "name"
            currentIndex: {
                for (var i = 0; i < page.themes.length; ++i) if (page.themes[i].id === page.darkId) return i
                return -1
            }
            onActivated: page.pick("theme/darkId", page.themes[index].id)
        }
    }

    InfoLabel {
        visible: page.followSystem
        text: { themeStore.revision; return themeStore.systemPrefersDark()
              ? qsTr("The system is in dark mode, so the keyboard uses the dark theme above.")
              : qsTr("The system is in light mode, so the keyboard uses the light theme below.") }
    }

    SectionHeader { text: page.followSystem ? qsTr("Light theme") : qsTr("Theme") }
    GridLayout {
        Layout.fillWidth: true
        columns: Math.max(2, Math.floor(width / 170))
        columnSpacing: 10
        rowSpacing: 10
        Repeater {
            model: page.themes
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                ThemeSwatch {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 96
                    info: modelData
                    selected: modelData.id === page.currentId
                    MouseArea {
                        anchors.fill: parent
                        onClicked: page.pick("theme/id", modelData.id)
                        onPressAndHold: menu.popup()
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        Layout.fillWidth: true
                        text: modelData.name
                        elide: Text.ElideRight
                        font.bold: modelData.id === page.currentId
                    }
                    ToolButton {
                        text: "⋮"
                        onClicked: menu.popup()
                    }
                }
                Menu {
                    id: menu
                    MenuItem { text: modelData.builtin ? qsTr("Customize a copy") : qsTr("Edit"); onTriggered: page.edit(modelData.id) }
                    MenuItem {
                        text: qsTr("Duplicate")
                        onTriggered: themeStore.duplicate(modelData.id, "")
                    }
                    MenuItem {
                        text: qsTr("Export")
                        onTriggered: {
                            var path = themeStore.exportTheme(modelData.id, documentsDir)
                            notice.show(path.length > 0 ? qsTr("Saved to %1").arg(path) : qsTr("Export failed"))
                        }
                    }
                    MenuItem {
                        text: qsTr("Delete")
                        enabled: !modelData.builtin
                        onTriggered: {
                            if (page.currentId === modelData.id) kbdSettings.reset("theme/id")
                            if (page.darkId === modelData.id) kbdSettings.reset("theme/darkId")
                            if (page.previewId === modelData.id) page.previewId = ""
                            themeStore.remove(modelData.id)
                        }
                    }
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 12
        Button {
            Layout.fillWidth: true
            highlighted: true
            text: qsTr("New theme")
            onClicked: page.edit(page.currentId)
        }
        Button {
            Layout.fillWidth: true
            text: qsTr("Import…")
            onClicked: importDialog.open()
        }
    }
    Label {
        id: notice
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        visible: text.length > 0
        opacity: 0.8
        function show(t) { text = t }
    }

    Dialog {
        id: importDialog
        parent: Overlay.overlay
        title: qsTr("Import theme")
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        width: parent.width - 32
        x: 16
        y: 64
        ColumnLayout {
            anchors.fill: parent
            InfoLabel { text: qsTr("Path of a theme .json file (for example one exported from another phone):") }
            TextField {
                id: importPath
                Layout.fillWidth: true
                text: documentsDir + "/"
                inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
            }
        }
        onAccepted: {
            var id = themeStore.importTheme(importPath.text)
            notice.show(id.length > 0 ? qsTr("Imported “%1”").arg(themeStore.info(id).name)
                                      : qsTr("Could not import %1").arg(importPath.text))
        }
    }

    KeyboardPreview {
        id: preview
        parent: page
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Math.min(implicitHeight, page.height * 0.4)
        // Re-read after edits (themeStore.revision) so a changed theme shows.
        themeValues: { themeStore.revision; return page.previewId.length > 0 ? themeStore.values(page.previewId) : ({}) }
        themeDark: { themeStore.revision; return page.previewId.length > 0 && themeStore.info(page.previewId).dark === true }
    }
}
