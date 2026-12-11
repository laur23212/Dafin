import QtQuick
import Drift

// Polaroid (Dafin Premium QML theme): the slider handle. Visual only: no input, network or files.
Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    // A camera lens: cream ring, dark glass, a glint that turns while it is held.
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "#FFFDF8"
        border.width: 1
        border.color: root.hovered || root.pressed ? Theme.primary : "#CFC6B8"
    }
    Rectangle {
        id: glass
        anchors.centerIn: parent
        width: parent.width * 0.62
        height: width
        radius: width / 2
        color: "#2B2622"
        rotation: root.pressed ? 90 : 0
        Behavior on rotation {
            NumberAnimation { duration: Theme.durationSlow; easing.type: Easing.OutCubic }
        }
        Rectangle {
            width: glass.width * 0.32
            height: width
            radius: width / 2
            x: glass.width * 0.18
            y: glass.height * 0.16
            color: "#B3FFFFFF"
        }
    }
}
