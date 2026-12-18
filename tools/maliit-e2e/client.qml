import QtQuick 2.12
import QtQuick.Window 2.12
import QtQuick.Controls 2.12
Window {
    width: 1280; height: 1024; visible: true; color: "#f4f4f4"
    TextField {
        id: field
        x: 40; y: 40; width: 800
        font.pixelSize: 28
        focus: true
        Component.onCompleted: { forceActiveFocus(); Qt.inputMethod.show() }
        onTextChanged: console.log("TEXT:", text)
    }
    Timer { interval: 1500; running: true; onTriggered: { field.forceActiveFocus(); Qt.inputMethod.show() } }
}
