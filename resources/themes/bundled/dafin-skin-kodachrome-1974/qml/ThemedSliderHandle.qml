import QtQuick
import Drift

// Kodachrome 1974: slider handle. Visual only: no input, network or files.
Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    // Halo on hover and while dragging.
    Rectangle {
        anchors.centerIn: parent
        width: parent.width + 10
        height: width
        radius: width / 2
        color: "#C8432B"
        opacity: root.pressed ? 0.3 : (root.hovered ? 0.18 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "#FBF3E0"
        border.width: 2
        border.color: root.pressed ? "#C8432B" : "#8E2815"
        Behavior on border.color {
            ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
}
