import QtQuick
import Drift

// Super 8 (Dafin Premium QML theme): the slider handle. Visual only: no input, network or files.
Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))
    readonly property real position: control && control.visualPosition !== undefined ? control.visualPosition : 0

    Rectangle {
        anchors.centerIn: parent
        width: parent.width + 10
        height: width
        radius: width / 2
        color: Theme.primary
        opacity: root.pressed ? 0.25 : (root.hovered ? 0.13 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    // A film reel that turns as the value moves.
    Rectangle {
        id: reel
        anchors.fill: parent
        radius: width / 2
        color: "#F3EBDD"
        border.width: 2
        border.color: Theme.primary
        rotation: root.position * 720
        Repeater {
            model: 3
            delegate: Rectangle {
                required property int index
                width: reel.width * 0.24
                height: width
                radius: width / 2
                color: "#2A251E"
                x: reel.width / 2 + Math.cos(index * 2.0944) * reel.width * 0.24 - width / 2
                y: reel.height / 2 + Math.sin(index * 2.0944) * reel.height * 0.24 - height / 2
            }
        }
        Rectangle {
            anchors.centerIn: parent
            width: reel.width * 0.16
            height: width
            radius: width / 2
            color: Theme.primary
        }
    }
}
