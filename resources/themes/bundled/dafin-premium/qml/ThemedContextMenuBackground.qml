import QtQuick
import Drift

// Dafin Premium: menus are rounded navy cards with a soft shadow. The shadow is a few faint
// rounded layers behind the card (no effects module needed). Visual only.
Item {
    id: root
    property var control

    readonly property real cornerRadius: Theme.c.themedContextMenu.radius

    Repeater {
        model: 5
        delegate: Rectangle {
            required property int index
            readonly property real spread: (index + 1) * 3
            x: -spread
            y: -spread + 4
            width: root.width + 2 * spread
            height: root.height + 2 * spread
            radius: root.cornerRadius + spread
            color: "#000000"
            opacity: 0.07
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
