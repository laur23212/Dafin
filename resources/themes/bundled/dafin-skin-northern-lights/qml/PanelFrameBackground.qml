import QtQuick
import Drift

// Northern Lights: panel surface. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    radius: control && control.radius !== undefined ? control.radius : Theme.radiusMd
    border.width: control && control.border ? control.border.width : 1
    border.color: control && control.border ? control.border.color : Theme.panelBorder
    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.lighter(Theme.panelBackground, 1.12) }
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
            height: parent.height * 0.5
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.alpha(Theme.primary, 0.09) }
                GradientStop { position: 1.0; color: Qt.alpha(Theme.primary, 0) }
            }
        }

    }
}
