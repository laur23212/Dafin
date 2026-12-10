import QtQuick
import Drift

// Tokyo Neon Rain: dialogs and windows made inside Dafin. Keeps the click guard and accessibility
// of the standard dialog background. Visual only: no network or files.
Rectangle {
    id: root
    property var control

    readonly property real cornerRadius: Theme.radiusLg
    radius: Theme.radiusLg
    border.width: 1
    border.color: Qt.alpha(Theme.primary, 0.7)
    gradient: Gradient {
        GradientStop { position: 0.0; color: Theme.raisedBackground }
        GradientStop { position: 1.0; color: Theme.appBackground }
    }

    Repeater {
        model: 6
        delegate: Rectangle {
            required property int index
            z: -1
            readonly property real spread: (index + 1) * 4
            x: -spread
            y: -spread + 6
            width: root.width + 2 * spread
            height: root.height + 2 * spread
            radius: root.cornerRadius + spread
            color: "#FF2E88"
            opacity: 0.05
        }
    }
    Item {
        anchors.fill: parent
        anchors.margins: 1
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

    }

    Accessible.role: Accessible.Dialog
    Accessible.name: control && control.title ? control.title : ""

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        preventStealing: true
        onPressed: (mouse) => { mouse.accepted = true }
    }
}
