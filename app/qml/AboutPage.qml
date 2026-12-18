import QtQuick 2.12
import QtQuick.Controls 2.12
import QtQuick.Layouts 1.12
import "components"

SettingsPage {
    title: qsTr("About")

    Label { text: qsTr("YumiBoard %1").arg(appVersion); font.pixelSize: 20 }
    InfoLabel { text: qsTr("A fast on-screen keyboard for Ubuntu Touch with swipe typing, downloadable languages and themes.") }

    SectionHeader { text: qsTr("License") }
    InfoLabel {
        text: qsTr("YumiBoard is free software under the MIT license. The license texts and third-party "
                   + "notices are included in the app (share/yumiboard/licenses).")
    }

    SectionHeader { text: qsTr("Privacy") }
    InfoLabel {
        text: qsTr("Everything you type stays on this phone. The keyboard itself never connects to the network; "
                   + "only this settings app connects to the internet, and only when you download a language.")
    }

    SectionHeader { text: qsTr("Language data") }
    Repeater {
        model: packManager.installed
        InfoLabel { text: (modelData.nativeName || modelData.name) + ": " + modelData.license }
    }
    InfoLabel {
        text: qsTr("Keyboard layouts are derived from FlorisBoard (Apache-2.0, © The FlorisBoard Contributors). "
                   + "Word lists come from the Helium314/aosp-dictionaries project; most are derived from the "
                   + "Leipzig Corpora Collection (CC BY 4.0).")
    }
}
