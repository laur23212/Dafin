import QtQuick
import Drift

// Handheld DMG: dialogs and windows made inside Dafin. Keeps the click guard and accessibility
// of the standard dialog background. Visual only: no network or files.
Rectangle {
    id: root
    property var control

    readonly property real cornerRadius: Theme.radiusLg
    radius: Theme.radiusLg
    border.width: 3
    border.color: Theme.primary
    gradient: Gradient {
        GradientStop { position: 0.0; color: Theme.panelBackground }
        GradientStop { position: 1.0; color: Theme.panelBackground }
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
            color: "#000000"
            opacity: 0.0
        }
    }
    Item {
        anchors.fill: parent
        anchors.margins: 1
        clip: true
        Rectangle {
            anchors.fill: parent
            anchors.margins: 2
            color: "transparent"
            border.width: 1
            border.color: Theme.border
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
