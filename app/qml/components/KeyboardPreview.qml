import QtQuick 2.12
import QtQuick.Window 2.12
import YumiBoard 1.0

// The real keyboard renderer in demo mode, sized like the system keyboard
// (portrait settings, relative to this window). Touch works for trying it out.
Rectangle {
    id: root
    property alias themeValues: kbd.themeValues
    property alias themeDark: kbd.themeDark
    property bool followSize: true
    readonly property real heightFraction: { kbdSettings.revision; return Number(kbdSettings.get("layout/heightPortrait")) }
    readonly property real widthFraction: { kbdSettings.revision; return Number(kbdSettings.get("layout/widthPortrait")) }
    readonly property string alignment: { kbdSettings.revision; return String(kbdSettings.get("layout/alignment")) }

    color: "transparent"
    implicitHeight: followSize ? Math.round(Window.height * heightFraction) : 260

    KeyboardItem {
        id: kbd
        objectName: "previewKeyboard"
        demo: true
        height: parent.height
        width: root.followSize ? Math.round(parent.width * root.widthFraction) : parent.width
        x: !root.followSize || root.alignment === "center" ? (parent.width - width) / 2
           : root.alignment === "right" ? parent.width - width : 0
    }
}
