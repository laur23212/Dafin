import QtQuick
import Drift

// Matrix Rain: switch. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool on: !!(control && control.checked === true)
    readonly property bool pressed: !!(control && control.down === true)

    radius: 2
    color: Theme.appBackground
    border.width: 1
    border.color: root.on ? "transparent" : Qt.alpha(Theme.primary, 0.35)
    opacity: control && control.enabled === false ? 0.5 : 1

    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        opacity: root.on ? 1 : 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Theme.primary }
            GradientStop { position: 1.0; color: Qt.darker(Theme.primary, 1.3) }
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
        radius: 1
        color: Theme.foreground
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
