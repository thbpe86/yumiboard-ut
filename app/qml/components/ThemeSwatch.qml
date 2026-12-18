import QtQuick 2.12

// Miniature keyboard drawn from a theme's summary colours
// (themeStore.info(): background, key, special, accent, text).
Rectangle {
    id: root
    property var info: ({})
    property bool selected: false

    radius: 8
    color: info.background || "#ddd"
    border.width: selected ? 3 : 1
    border.color: selected ? (info.accent || "#e95420") : Qt.rgba(0.5, 0.5, 0.5, 0.4)
    implicitWidth: 150
    implicitHeight: 96

    Column {
        anchors.centerIn: parent
        spacing: 4
        Repeater {
            model: 3
            Row {
                spacing: 4
                anchors.horizontalCenter: parent.horizontalCenter
                Repeater {
                    model: index === 2 ? 5 : 7 - index
                    Rectangle {
                        width: 14; height: 16; radius: 3
                        color: root.info.key || "#fff"
                        Text {
                            anchors.centerIn: parent
                            text: "a"
                            font.pixelSize: 10
                            color: root.info.text || "#000"
                        }
                    }
                }
            }
        }
        Row {
            spacing: 4
            anchors.horizontalCenter: parent.horizontalCenter
            Rectangle { width: 22; height: 16; radius: 3; color: root.info.special || "#bbb" }
            Rectangle { width: 54; height: 16; radius: 3; color: root.info.key || "#fff" }
            Rectangle { width: 22; height: 16; radius: 3; color: root.info.accent || "#e95420" }
        }
    }
}
