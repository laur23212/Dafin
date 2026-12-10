import QtQuick
import Drift

// Trinitron Broadcast: the header bar under the title bar. Visual only.
Rectangle {
    id: root
    property var control

    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.lighter(Theme.panelBackground, 1.1) }
        GradientStop { position: 1.0; color: Qt.darker(Theme.panelBackground, 1.2) }
    }
    Item {
        anchors.fill: parent
        anchors.margins: 0
        clip: true
        Repeater {
            model: Math.min(40, Math.ceil(parent.height / 4))
            delegate: Rectangle {
                required property int index
                y: index * 4 + 2
                width: parent.width
                height: 1
                color: "#000000"
                opacity: 0.16
            }
        }

    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: Qt.alpha(Theme.primary, 0.5)
    }
}
