import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12

Page {
    title: qsTr("YumiBoard")

    ListView {
        anchors.fill: parent
        header: Pane {
            width: parent ? parent.width : 0
            visible: !(setupHelper.linked && setupHelper.active)
            height: visible ? implicitHeight : 0
            contentItem: ColumnLayout {
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    font.bold: true
                    text: setupHelper.linked ? qsTr("The keyboard is installed but not active.")
                                             : qsTr("The keyboard is not set up yet.")
                }
                Button {
                    text: qsTr("Set up")
                    highlighted: true
                    onClicked: window.push("SetupPage.qml")
                }
            }
        }
        model: [
            { page: "SetupPage.qml", title: qsTr("Setup"), sub: qsTr("Activate the keyboard") },
            { page: "LanguagesPage.qml", title: qsTr("Languages"), sub: qsTr("Layouts, dictionaries, downloads") },
            { page: "LayoutPage.qml", title: qsTr("Layout & size"), sub: qsTr("Height, width, number row, Tab, Enter, symbols") },
            { page: "TypingPage.qml", title: qsTr("Typing"), sub: qsTr("Swipe, suggestions, autocorrect") },
            { page: "ThemesPage.qml", title: qsTr("Themes"), sub: qsTr("Choose, create and edit themes") },
            { page: "FeedbackPage.qml", title: qsTr("Sound & vibration"), sub: qsTr("Key sounds, haptics, key preview") },
            { page: "AboutPage.qml", title: qsTr("About"), sub: qsTr("Version and licenses") }
        ]
        delegate: ItemDelegate {
            width: ListView.view.width
            onClicked: window.push(modelData.page)
            contentItem: ColumnLayout {
                spacing: 2
                Label { text: modelData.title; font.pixelSize: 17; Layout.fillWidth: true }
                Label { text: modelData.sub; opacity: 0.65; font.pixelSize: 13; Layout.fillWidth: true; elide: Text.ElideRight }
            }
        }
    }
}
