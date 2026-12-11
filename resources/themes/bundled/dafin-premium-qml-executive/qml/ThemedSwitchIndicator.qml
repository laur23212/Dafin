import QtQuick
import Drift

// Executive (Dafin Premium QML theme): switches; the knob glides across with a small spring. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool on: !!(control && control.checked === true)
    readonly property bool pressed: !!(control && control.down === true)
    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"

    radius: 5
    color: Theme.panelMuted
    border.width: 1
    border.color: root.on ? "transparent" : (root.lightLook ? Theme.panelBorder : Theme.scrollbarHandle)
    opacity: control && control.enabled === false ? 0.5 : 1

    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        opacity: root.on ? 1 : 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Theme.primary }
            GradientStop { position: 1.0; color: Theme.primary }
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
            NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutBack; easing.overshoot: 0.6 }
        }
        Behavior on scale {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
        Rectangle {
            anchors.fill: parent
            radius: 3
            color: "#FFFFFF"
            border.width: root.lightLook ? 1 : 0
            border.color: Qt.rgba(0, 0, 0, 0.08)
        }
    }
}
