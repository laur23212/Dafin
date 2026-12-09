import QtQuick
import Drift

// Dafin: the Export window's two tabs, as in Filmora (Local / Device / Social Media). "Local" is
// the file you describe: format (MP4, MOV, MKV, AVI, GIF, MP3, WAV...), size, frame rate and
// quality. "Platform specific" makes a file that fits a chat app's or an email's size limit, or
// suits a social site. GIF and audio are formats in the Local tab's Format drop-down now, not tabs.
Row {
    id: bar
    required property var dialog
    spacing: Theme.spacingMd

    ThemedToggleButton {
        text: qsTr("Local")
        tooltip: qsTr("Choose the format, size and quality yourself")
        checked: bar.dialog.exportTab === "local"
        onClicked: {
            if (bar.dialog.exportTab === "local")
                return
            bar.dialog.exportTab = "local"
            bar.dialog.advancedOpen = false
            bar.dialog.syncComboIndices()
        }
    }

    ThemedToggleButton {
        text: qsTr("Platform specific")
        tooltip: qsTr("WhatsApp, Discord, Messenger, email, YouTube, TikTok, Instagram")
        checked: bar.dialog.exportTab === "platform"
        onClicked: {
            if (bar.dialog.exportTab === "platform")
                return
            bar.dialog.exportTab = "platform"
            bar.dialog.advancedOpen = false
            if (bar.dialog.platformId === "" && bar.dialog.socialId === "")
                bar.dialog.pickPlatform("whatsapp")
            else
                bar.dialog.applyPlatformPlan()
        }
    }
}
