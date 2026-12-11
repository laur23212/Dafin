import QtQuick
import Drift

// Chroma RGB (Dafin Premium QML theme): buttons. Visual only: no input, network or files.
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
    clip: true
    color: {
        if (root.primary)
            return "transparent"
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
                               : (root.primary ? "transparent"
                                               : (root.lightLook ? Theme.panelBorder : Qt.lighter(Theme.panelMuted, 1.15)))
    opacity: root.enabledState ? 1 : 0.6

    Behavior on color {
        ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }

    // The fill of the primary button.
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        visible: root.primary
        opacity: !root.enabledState ? 0.5 : (root.pressed ? 0.75 : (root.hovered ? 0.92 : 1))
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Theme.exportGradientTop }
            GradientStop { position: 1.0; color: Theme.exportGradientBottom }
        }
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    // A light that crosses the primary button once each time the pointer comes onto it.
    Rectangle {
        id: sheen
        visible: root.primary && false
        width: root.height * 1.6
        height: root.height
        y: 0
        x: root.hovered ? root.width + width : -width * 1.5
        rotation: 0
        opacity: 0.9
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#00FFFFFF" }
            GradientStop { position: 0.5; color: "#55FFFFFF" }
            GradientStop { position: 1.0; color: "#00FFFFFF" }
        }
        Behavior on x {
            enabled: root.hovered && Theme.durationFast > 0
            NumberAnimation { duration: 650; easing.type: Easing.OutCubic }
        }
    }

    // While the pointer is on the button, its edge runs through the rainbow.
    Rectangle {
        id: rgbEdge
        anchors.fill: parent
        radius: root.radius
        color: "transparent"
        border.width: 2
        visible: root.hovered && root.enabledState
        property real hue: 0
        border.color: Qt.hsla(rgbEdge.hue, 0.9, 0.58, 1)
        NumberAnimation on hue {
            running: rgbEdge.visible && Theme.durationFast > 0
            loops: Animation.Infinite
            from: 0
            to: 1
            duration: 1500
        }
    }
}
