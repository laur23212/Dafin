import QtQuick
import Drift

// Dafin Premium: a pill switch. Off is a navy track; on is the green-to-blue gradient of the
// update window. The white knob glides across and shrinks a little while pressed.
// Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool on: !!(control && control.checked === true)
    readonly property bool pressed: !!(control && control.down === true)

    radius: height / 2
    color: "#2A344E"
    border.width: 1
    border.color: root.on ? "transparent" : "#3A4768"
    opacity: control && control.enabled === false ? 0.5 : 1

    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        opacity: root.on ? 1 : 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#2BB884" }
            GradientStop { position: 1.0; color: "#3A8DF0" }
        }
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    Rectangle {
        id: knob
        x: root.on ? parent.width - width - 3 : 3
        y: 3
        width: parent.height - 6
        height: width
        radius: width / 2
        color: "#F4F7FB"
        scale: root.pressed ? 0.9 : 1.0
        Behavior on x {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easingInOut }
        }
        Behavior on scale {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
}
