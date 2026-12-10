import QtQuick
import Drift

// Vaporwave Sunset: combo box drop-downs. Visual only.
Item {
    id: root
    property var control

    readonly property real cornerRadius: Theme.c.themedComboBox.popupRadius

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
            color: "#FF4FD8"
            opacity: 0.035
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: root.cornerRadius
        border.width: 1
        border.color: Qt.alpha(Theme.exportGlow, 0.55)
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.raisedBackground }
            GradientStop { position: 1.0; color: Theme.panelBackground }
        }
    }
}
