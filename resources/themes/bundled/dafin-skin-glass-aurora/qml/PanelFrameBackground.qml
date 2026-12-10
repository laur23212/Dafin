import QtQuick
import Drift

// Glass Aurora: panel surface. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    radius: control && control.radius !== undefined ? control.radius : Theme.radiusMd
    border.width: control && control.border ? control.border.width : 1
    border.color: control && control.border ? control.border.color : Theme.panelBorder
    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.alpha(Theme.raisedBackground, 0.92) }
        GradientStop { position: 1.0; color: Qt.alpha(Theme.panelBackground, 0.92) }
    }

    Item {
        anchors.fill: parent
        anchors.margins: 2
        clip: true
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: parent.height * 0.4
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#18FFFFFF" }
                GradientStop { position: 1.0; color: "#00FFFFFF" }
            }
        }
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            height: 1
            color: "#3DFFFFFF"
        }

    }
}
