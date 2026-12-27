import QtQuick
import Drift

// Dafin: AI › Improve accent. The controls are shared with the Speech tab (AccentControls).
AiToolPage {
    id: root

    description: qsTr("Changes the accent of a voice recording and keeps it the same voice, in sync with the picture. Runs on this computer; nothing is uploaded.")

    AccentControls {
        width: root.contentWidth
    }
}
