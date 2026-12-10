import QtQuick
import Drift

// Obsidian Gold: switch. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool on: !!(control && control.checked === true)
    readonly property bool pressed: !!(control && control.down === true)

    radius: 3
    color: Theme.panelMuted
    border.width: 1
    border.color: root.on ? "transparent" : Qt.alpha(Theme.primary, 0.35)
    opacity: control && control.enabled === false ? 0.5 : 1

    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        opacity: root.on ? 1 : 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#B88A22" }
            GradientStop { position: 1.0; color: "#F0D27A" }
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
        radius: 2
        color: "#F2EAD8"
        border.width: 0
        border.color: "transparent"
        scale: root.pressed ? 0.9 : 1.0
        Behavior on x {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easingInOut }
        }
        Behavior on scale {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
}
