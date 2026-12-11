import QtQuick
import Drift

// Lo-fi Nights (Dafin Premium QML theme): the slider handle. Visual only: no input, network or files.
Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    Rectangle {
        anchors.centerIn: parent
        width: parent.width + 10
        height: width
        radius: width / 2
        color: "#FFB38A"
        opacity: root.pressed ? 0.25 : (root.hovered ? 0.14 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    // A vinyl record that spins while it is held.
    Rectangle {
        id: vinyl
        anchors.fill: parent
        radius: width / 2
        color: "#15151C"
        border.width: 1
        border.color: root.hovered || root.pressed ? "#FFB38A" : "#3A3A48"
        Rectangle {
            anchors.centerIn: parent
            width: parent.width * 0.72
            height: width
            radius: width / 2
            color: "transparent"
            border.width: 1
            border.color: "#2C2C38"
        }
        Rectangle {
            anchors.centerIn: parent
            width: parent.width * 0.4
            height: width
            radius: width / 2
            color: "#FFB38A"
            Rectangle {
                width: parent.width * 0.5
                height: 1.5
                x: parent.width * 0.5
                y: parent.height / 2
                color: "#B5A3FF"
            }
        }
        RotationAnimation on rotation {
            running: root.pressed && Theme.durationFast > 0
            loops: Animation.Infinite
            from: 0
            to: 360
            duration: 1400
        }
    }
}
