import QtQuick
import Drift

// Zen Garden (Dafin Premium QML theme): switches; the knob glides across with a small spring. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool on: !!(control && control.checked === true)
    readonly property bool pressed: !!(control && control.down === true)
    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"

    radius: height / 2
    color: "#E3E6DC"
    border.width: 1
    border.color: root.on ? "transparent" : (root.lightLook ? Theme.panelBorder : Theme.scrollbarHandle)
    opacity: control && control.enabled === false ? 0.5 : 1

    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        opacity: root.on ? 1 : 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#4F7F5B" }
            GradientStop { position: 1.0; color: "#6F9A76" }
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
            NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutBack; easing.overshoot: 0.8 }
        }
        Behavior on scale {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
        Rectangle {
            anchors.fill: parent
            radius: height / 2
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#FFFFFF" }
                GradientStop { position: 1.0; color: "#ECEFE6" }
            }
            border.width: 1
            border.color: "#1F2A2210"
        }
    }
}
