import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12

ApplicationWindow {
    id: window
    visible: true
    width: 412
    height: 870
    title: qsTr("YumiBoard")

    function push(page, props) { stack.push(Qt.resolvedUrl(page), props || {}) }

    header: ToolBar {
        RowLayout {
            anchors.fill: parent
            ToolButton {
                text: "‹"
                font.pixelSize: 28
                visible: stack.depth > 1
                onClicked: stack.pop()
            }
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: stack.depth > 1 ? 0 : 16
                text: stack.currentItem && stack.currentItem.title ? stack.currentItem.title : window.title
                font.pixelSize: 20
                elide: Label.ElideRight
            }
        }
    }

    StackView {
        id: stack
        anchors.fill: parent
        initialItem: Qt.resolvedUrl("HomePage.qml")
        // Testing aid (YUMIBOARD_START_PAGE): "Themes", or "ThemeEditor:<theme id>".
        Component.onCompleted: {
            if (startPage.length === 0) return
            var parts = startPage.split(":")
            window.push(parts[0] + "Page.qml", parts.length > 1 ? { themeId: parts[1] } : {})
        }
    }

    // Android-style back for keyboards with an Escape key / desktop testing.
    Shortcut { sequence: StandardKey.Back; onActivated: if (stack.depth > 1) stack.pop() }
}
