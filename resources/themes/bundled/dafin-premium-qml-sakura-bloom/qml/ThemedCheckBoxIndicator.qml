import QtQuick
import Drift

// Sakura Bloom (Dafin Premium QML theme): check boxes; the box fills and the tick springs in. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool checked: !!(control && control.checked === true)
    readonly property bool hovered: !!(control && control.hovered === true)
    readonly property bool focused: !!(control && control.visualFocus === true)
    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"

    radius: 6
    color: root.checked ? "transparent" : (root.hovered ? Theme.popoverHover : (root.lightLook ? "#FFFFFF" : Theme.panelBackground))
    border.width: root.checked ? 0 : 1
    border.color: root.hovered ? Theme.mutedForeground : Theme.panelBorder
    opacity: control && control.enabled === false ? 0.5 : 1

    Rectangle {
        id: fillBox
        anchors.fill: parent
        radius: parent.radius
        opacity: root.checked ? 1 : 0
        scale: root.checked ? 1 : 0.6
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.exportGradientTop }
            GradientStop { position: 1.0; color: Theme.exportGradientBottom }
        }
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
        Behavior on scale {
            NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutBack; easing.overshoot: 2.2 }
        }
    }

    // The tick: a short and a long stroke, drawn in after the box fills.
    Item {
        id: tick
        anchors.centerIn: parent
        width: parent.width * 0.62
        height: parent.height * 0.62
        rotation: -45
        opacity: root.checked ? 1 : 0
        scale: root.checked ? 1 : 0.4
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
        Behavior on scale {
            NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutBack; easing.overshoot: 2.5 }
        }
        Rectangle {
            x: tick.width * 0.12
            y: tick.height * 0.22
            width: Math.max(2, tick.width * 0.16)
            height: tick.height * 0.42
            radius: width / 2
            color: Theme.primaryForeground
        }
        Rectangle {
            x: tick.width * 0.12
            y: tick.height * 0.22 + tick.height * 0.42 - height
            width: tick.width * 0.82
            height: Math.max(2, tick.width * 0.16)
            radius: height / 2
            color: Theme.primaryForeground
        }
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: -3
        radius: root.radius + 3
        color: "transparent"
        border.width: 2
        border.color: Theme.focusRing
        visible: root.focused
    }
}
