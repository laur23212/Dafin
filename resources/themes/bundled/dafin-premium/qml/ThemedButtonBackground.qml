import QtQuick
import Drift

// Dafin Premium: rounded buttons. Primary is the green-to-blue gradient of the update window,
// secondary a navy pill that dims on hover and press, ghost and destructive stay flat until
// touched. Visual only: no input, network or files.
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
    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"

    implicitHeight: Theme.controlHeight
    radius: control && control.radius !== undefined ? control.radius : Theme.radiusSm
    color: {
        if (root.primary)
            return !root.enabledState && root.lightLook ? Theme.panelMuted : "transparent"
        if (root.flat)
            return root.pressed ? Theme.panelMuted : (root.hovered && root.enabledState ? Theme.popoverHover : "transparent")
        if (!root.enabledState)
            return Theme.raisedBackground
        if (root.lightLook)
            return root.pressed ? Theme.panelMuted : (root.hovered ? Theme.popoverHover : Theme.raisedBackground)
        return root.pressed ? Theme.panelMuted : (root.hovered ? Qt.lighter(Theme.panelMuted, 1.1) : Qt.darker(Theme.panelMuted, 1.1))
    }
    border.width: root.focused ? 2 : (root.primary || root.flat ? 0 : 1)
    border.color: root.focused ? Theme.c.themedButton.focusBorder
                               : (root.lightLook ? Theme.panelBorder : Qt.lighter(Theme.panelMuted, 1.15))
    opacity: root.enabledState ? 1 : (root.lightLook ? 0.75 : 0.6)

    Behavior on color {
        ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }

    // The gradient fill of the primary button.
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        visible: root.primary && (root.enabledState || !root.lightLook)
        opacity: !root.enabledState ? 0.5 : (root.pressed ? 0.7 : (root.hovered ? 0.88 : 1))
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Theme.exportGradientTop }
            GradientStop { position: 1.0; color: Theme.exportGradientBottom }
        }
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
}
