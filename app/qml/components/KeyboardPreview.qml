import QtQuick 2.12
import QtQuick.Window 2.12
import YumiBoard 1.0

// The real keyboard renderer in demo mode, following the app's settings
// (keys, theme, suggestion bar) and sized like the system keyboard for this
// window's orientation. Touch works for trying it out.
Rectangle {
    id: root
    property alias themeValues: kbd.themeValues
    property alias themeDark: kbd.themeDark
    property bool followSize: true
    readonly property bool landscape: Window.width > Window.height
    readonly property real heightFraction: { kbdSettings.revision; return Number(kbdSettings.get(landscape ? "layout/heightLandscape" : "layout/heightPortrait")) }
    readonly property real widthFraction: { kbdSettings.revision; return Number(kbdSettings.get(landscape ? "layout/widthLandscape" : "layout/widthPortrait")) }
    readonly property real bottomPadding: { kbdSettings.revision; return Number(kbdSettings.get("layout/bottomPadding")) * kbd.dpScale }
    readonly property string alignment: { kbdSettings.revision; return String(kbdSettings.get("layout/alignment")) }

    color: "transparent"
    implicitHeight: followSize ? Math.round(Window.height * heightFraction + bottomPadding) : 260 + bottomPadding

    KeyboardItem {
        id: kbd
        objectName: "previewKeyboard"
        demo: true
        settings: kbdSettings
        landscape: root.landscape
        height: parent.height
        width: root.followSize ? Math.round(parent.width * root.widthFraction) : parent.width
        x: !root.followSize || root.alignment === "center" ? (parent.width - width) / 2
           : root.alignment === "right" ? parent.width - width : 0
    }
}
