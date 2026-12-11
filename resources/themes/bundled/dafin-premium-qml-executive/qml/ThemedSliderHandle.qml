import QtQuick
import Drift

// Executive (Dafin Premium QML theme): the slider handle. Visual only: no input, network or files.
Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    // A fader cap: an upright rounded block with a grip line.
    Rectangle {
        anchors.centerIn: parent
        width: Math.round(parent.width * 0.62)
        height: parent.height
        radius: 3
        color: "#FFFFFF"
        border.width: 1
        border.color: root.pressed || root.hovered ? Theme.primary : Theme.panelBorder
        Behavior on border.color {
            ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
        Rectangle {
            anchors.centerIn: parent
            width: parent.width - 4
            height: 2
            color: Theme.primary
        }
    }
}
