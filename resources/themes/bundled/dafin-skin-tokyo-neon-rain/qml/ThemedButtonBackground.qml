import QtQuick
import Drift

// Tokyo Neon Rain: buttons (primary, secondary, ghost, destructive). Visual only.
Rectangle {
    id: root
    property var control

    readonly property string variant: control && control.variant ? control.variant : "secondary"
    readonly property bool pressed: !!(control && control.down === true)
    readonly property bool hovered: !!(control && control.hovered === true)
    readonly property bool focused: !!(control && control.visualFocus === true)
    readonly property bool enabledState: !(control && control.enabled === false)
    readonly property bool primary: variant === "primary"
    readonly property bool flat: variant === "ghost" || variant === "destructive"

    implicitHeight: Theme.controlHeight
    radius: control && control.radius !== undefined ? control.radius : Theme.radiusSm
    color: {
        if (root.primary)
            return "transparent"
        if (root.flat)
            return root.pressed ? Theme.panelMuted : (root.hovered && root.enabledState ? Theme.popoverHover : "transparent")
        if (!root.enabledState)
            return Theme.raisedBackground
        return root.pressed ? Theme.raisedBackground : (root.hovered ? Qt.lighter(Theme.panelMuted, 1.3) : Theme.panelMuted)
    }
    border.width: root.focused ? 2 : (root.primary || root.flat ? 0 : 1)
    border.color: root.focused ? Theme.c.themedButton.focusBorder : Qt.alpha(Theme.exportGlow, 0.55)
    opacity: root.enabledState ? 1 : 0.6

    Behavior on color {
        ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }

    // Primary fill.
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        visible: root.primary
        border.width: 0
        border.color: "transparent"
        opacity: !root.enabledState ? 0.5 : (root.pressed ? 0.72 : (root.hovered ? 0.9 : 1))
        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0.0; color: "#FF4E9C" }
            GradientStop { position: 1.0; color: Theme.exportGradientBottom }
        }
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
    Item {
        anchors.fill: parent
        anchors.margins: 1
        clip: true
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: "#59FFFFFF"
        }

    }
}
