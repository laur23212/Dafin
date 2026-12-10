import QtQuick
import Drift

// Vaporwave Sunset: panel surface. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    radius: Theme.c.assetsPanel.radius
    border.width: Theme.c.assetsPanel.borderWidth
    border.color: Theme.panelBorder
    gradient: Gradient {
        GradientStop { position: 0.0; color: Theme.raisedBackground }
        GradientStop { position: 1.0; color: Theme.panelBackground }
    }

    Item {
        anchors.fill: parent
        anchors.margins: 2
        clip: true
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 2
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "#99FF4FD8" }
                GradientStop { position: 1.0; color: "#992CE6F5" }
            }
        }

    }
}
