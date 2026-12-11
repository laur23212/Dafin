import QtQuick
import Drift

// Dafin Premium: a white knob (in light and dark themes) with a soft halo that appears on hover and while dragging.
// Visual only: no input, network or files.
Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    // Halo.
    Rectangle {
        anchors.centerIn: parent
        width: parent.width + 10
        height: width
        radius: width / 2
        color: Theme.exportGlow
        opacity: root.pressed ? 0.28 : (root.hovered ? 0.16 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "#FFFFFF"
        border.width: 2
        border.color: root.pressed ? Theme.exportGlow : Theme.primary
        Behavior on border.color {
            ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
}
