import QtQuick
import Drift

// Sakura Bloom (Dafin Premium QML theme): switches; the knob glides across with a small spring. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool on: !!(control && control.checked === true)
    readonly property bool pressed: !!(control && control.down === true)
    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"

    radius: height / 2
    color: "#F3DCE6"
    border.width: 1
    border.color: root.on ? "transparent" : (root.lightLook ? Theme.panelBorder : Theme.scrollbarHandle)
    opacity: control && control.enabled === false ? 0.5 : 1

    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        opacity: root.on ? 1 : 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Theme.exportGradientTop }
            GradientStop { position: 1.0; color: Theme.exportGradientBottom }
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
            NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutBack; easing.overshoot: 2.0 }
        }
        Behavior on scale {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: "#FFFFFF"
            border.width: 1
            border.color: Qt.rgba(0, 0, 0, 0.06)
        }
        Text {
            anchors.centerIn: parent
            text: "\u2665"
            color: Theme.primary
            font.pixelSize: Math.max(8, parent.height * 0.7)
            opacity: root.on ? 1 : 0
            scale: root.on ? 1 : 0.3
            Behavior on opacity {
                NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
            }
            Behavior on scale {
                NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutBack; easing.overshoot: 3 }
            }
        }
    }
}
