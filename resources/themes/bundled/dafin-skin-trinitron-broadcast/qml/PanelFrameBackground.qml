import QtQuick
import Drift

// Trinitron Broadcast: panel surface. Visual only: no input, network or files.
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
        Repeater {
            model: Math.min(260, Math.ceil(parent.height / 4))
            delegate: Rectangle {
                required property int index
                y: index * 4 + 2
                width: parent.width
                height: 1
                color: "#000000"
                opacity: 0.2
            }
        }

    }
}
