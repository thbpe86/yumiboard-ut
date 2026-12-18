import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12

// A scrollable page of settings rows. Children go into a ColumnLayout.
Page {
    id: page
    default property alias content: column.data
    property alias column: column
    property real reservedBottom: 0

    Flickable {
        id: flick
        anchors.fill: parent
        // Below the keyboard (it covers any bottom preview too), so every
        // field can be scrolled above it.
        anchors.bottomMargin: Math.max(page.reservedBottom, keyboardSpace.keyboardHeight)
        contentWidth: width
        contentHeight: column.height + 32
        clip: true
        ScrollIndicator.vertical: ScrollIndicator {}

        ColumnLayout {
            id: column
            x: 16
            y: 8
            width: flick.width - 32
            spacing: 4
        }
    }

    KeyboardSpace { id: keyboardSpace; flickable: flick }
}
