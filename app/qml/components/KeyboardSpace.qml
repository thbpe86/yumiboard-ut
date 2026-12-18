import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Window 2.15

// Keeps text fields usable while the on-screen keyboard is up.
//
// On Ubuntu Touch the app window is not resized when the keyboard opens, so
// the page has to make room itself: give `height` (the keyboard's height in
// this window's units) to the flickable as a bottom margin, and this item
// scrolls the focused field of `flickable` into the part left visible.
Item {
    id: root
    property Flickable flickable
    property real margin: 16

    // Maliit reports the keyboard rectangle in device pixels; Qt Quick works
    // in logical ones.
    // Capped so a bogus report can never leave the page without any room.
    readonly property real keyboardHeight: Qt.inputMethod.visible
        ? Math.min(Qt.inputMethod.keyboardRectangle.height / Math.max(1, Screen.devicePixelRatio),
                   ApplicationWindow.window ? ApplicationWindow.window.height * 0.75 : 1e9)
        : 0
    readonly property Item focusItem: ApplicationWindow.window ? ApplicationWindow.window.activeFocusItem : null

    visible: false

    function ensureVisible() {
        var f = flickable, item = focusItem
        if (!f || !item || keyboardHeight <= 0 || !f.visible)
            return
        var p = item
        while (p && p !== f.contentItem)
            p = p.parent
        if (!p)
            return
        // A whole field when it fits, otherwise just the text cursor.
        var r
        if (item.height > f.height / 2 && item.cursorRectangle !== undefined) {
            var c = item.cursorRectangle
            r = item.mapToItem(f.contentItem, c.x, c.y, Math.max(1, c.width), c.height)
        } else {
            r = item.mapToItem(f.contentItem, 0, 0, item.width, item.height)
        }
        var y = f.contentY
        if (r.y + r.height + margin > y + f.height)
            y = r.y + r.height + margin - f.height
        if (r.y - margin < y)
            y = r.y - margin
        var maxY = f.originY + Math.max(0, f.contentHeight - f.height)
        f.contentY = Math.max(f.originY, Math.min(maxY, y))
    }

    onKeyboardHeightChanged: Qt.callLater(ensureVisible)
    onFocusItemChanged: Qt.callLater(ensureVisible)
    Connections {
        target: root.focusItem
        ignoreUnknownSignals: true
        function onCursorRectangleChanged() { Qt.callLater(root.ensureVisible) }
    }
    Connections {
        target: root.flickable
        function onHeightChanged() { Qt.callLater(root.ensureVisible) }
    }
}
