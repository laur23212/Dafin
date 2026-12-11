import QtQuick
import Drift

// Royal Velvet (Dafin Premium QML theme): switches; the knob glides across with a small spring. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool on: !!(control && control.checked === true)
    readonly property bool pressed: !!(control && control.down === true)
    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"

    radius: height / 2
    color: "#231A38"
    border.width: 1
    border.color: root.on ? "#E8C77A" : (root.lightLook ? Theme.panelBorder : Theme.scrollbarHandle)
    opacity: control && control.enabled === false ? 0.5 : 1

    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        opacity: root.on ? 1 : 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#3A2A62" }
            GradientStop { position: 1.0; color: "#4A3478" }
        }
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    Item {
        id: knob
        x: root.on ? parent.width - width - 3 : 3
        y: 3
        width: parent.height - 6
        height: width
        scale: root.pressed ? 0.88 : 1.0
        Behavior on x {
            NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutBack; easing.overshoot: 1.0 }
        }
        Behavior on scale {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
        Rectangle {
            anchors.fill: parent
            radius: width / 2
            border.width: 1
            border.color: "#FFF2C9"
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#F7E3A8" }
                GradientStop { position: 1.0; color: "#B8913E" }
            }
        }
    }
}
