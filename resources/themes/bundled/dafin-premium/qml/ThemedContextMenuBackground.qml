import QtQuick
import Drift

// Dafin Premium: menus are rounded navy cards with a soft shadow. The shadow is a few faint
// rounded layers behind the card (no effects module needed). Visual only.
Item {
    id: root
    property var control

    readonly property real cornerRadius: Theme.c.themedContextMenu.radius

    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"

    Repeater {
        model: 6
        delegate: Rectangle {
            required property int index
            readonly property real spread: (index + 1) * 2.5
            x: -spread
            y: -spread + 4
            width: root.width + 2 * spread
            height: root.height + 2 * spread
            radius: root.cornerRadius + spread
            color: root.lightLook ? "#101828" : "#000000"
            opacity: root.lightLook ? 0.022 : 0.06
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: root.cornerRadius
        border.width: 1
        border.color: Theme.panelBorder
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.raisedBackground }
            GradientStop { position: 1.0; color: Theme.panelBackground }
        }
    }
}
