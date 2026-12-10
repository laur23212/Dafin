import QtQuick
import Drift

// Handheld DMG: panel surface. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    radius: Theme.c.assetsPanel.radius
    border.width: Theme.c.assetsPanel.borderWidth
    border.color: Theme.panelBorder
    gradient: Gradient {
        GradientStop { position: 0.0; color: Theme.panelBackground }
        GradientStop { position: 1.0; color: Theme.panelBackground }
    }

    Item {
        anchors.fill: parent
        anchors.margins: 3
        clip: true
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            color: "transparent"
            border.width: Theme.c.assetsPanel.borderWidth
            border.color: Qt.alpha(Theme.border, 0.5)
        }

    }
}
