import QtQuick 2.12
import YumiBoard 1.0

// Desktop harness: a fake phone screen with a text area and the real keyboard.
Rectangle {
    id: root
    color: "#f4f4f4"

    Text {
        id: editor
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 }
        height: parent.height - keyboard.height - 32
        wrapMode: Text.Wrap
        textFormat: Text.StyledText
        font.pixelSize: 20
        text: sink.display
    }

    Text {
        anchors { right: parent.right; bottom: keyboard.top; margins: 6 }
        font.pixelSize: 11
        color: "#888"
        text: sink.status
    }

    KeyboardItem {
        id: keyboard
        objectName: "keyboard"
        controller: kbController
        width: sink.keyboardWidth
        height: sink.keyboardHeight
        x: sink.keyboardX
        anchors.bottom: parent.bottom
    }
}
