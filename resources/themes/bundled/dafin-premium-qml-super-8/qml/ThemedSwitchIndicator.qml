import QtQuick
import Drift

// Super 8 (Dafin Premium QML theme): switches; the knob glides across with a small spring. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool on: !!(control && control.checked === true)
    readonly property bool pressed: !!(control && control.down === true)
    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"

    radius: height / 2
    color: "#26231E"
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
            NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutBack; easing.overshoot: 1.2 }
        }
        Behavior on scale {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
        Rectangle {
            id: switchReel
            anchors.fill: parent
            radius: width / 2
            color: "#F3EBDD"
            rotation: root.on ? 240 : 0
            Behavior on rotation {
                NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutCubic }
            }
            Repeater {
                model: 3
                delegate: Rectangle {
                    required property int index
                    width: switchReel.width * 0.22
                    height: width
                    radius: width / 2
                    color: "#3A3329"
                    x: switchReel.width / 2 + Math.cos(index * 2.0944) * switchReel.width * 0.23 - width / 2
                    y: switchReel.height / 2 + Math.sin(index * 2.0944) * switchReel.height * 0.23 - height / 2
                }
            }
        }
    }
}
