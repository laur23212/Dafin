import QtQuick
import Drift

// Tokyo Neon Rain: panel surface. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    radius: control && control.radius !== undefined ? control.radius : Theme.radiusMd
    border.width: control && control.border ? control.border.width : 1
    border.color: control && control.border ? control.border.color : Theme.panelBorder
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
            anchors.top: parent.top
            height: 1
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: Qt.alpha(Theme.primary, 0.9) }
                GradientStop { position: 1.0; color: Qt.alpha(Theme.exportGlow, 0.9) }
            }
        }
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 8
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#26FF2E88" }
                GradientStop { position: 1.0; color: "#00FF2E88" }
            }
        }

    }
}
