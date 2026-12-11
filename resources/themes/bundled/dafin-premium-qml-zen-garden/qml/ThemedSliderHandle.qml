import QtQuick
import Drift

// Zen Garden (Dafin Premium QML theme): the slider handle. Visual only: no input, network or files.
Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    // A river pebble, a little wider than tall.
    Rectangle {
        anchors.centerIn: parent
        width: parent.width + 8
        height: parent.height * 0.8 + 8
        radius: height / 2
        color: "#4F7F5B"
        opacity: root.pressed ? 0.22 : (root.hovered ? 0.12 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
    Rectangle {
        anchors.centerIn: parent
        width: parent.width
        height: parent.height * 0.8
        radius: height / 2
        border.width: 1
        border.color: "#5E6957"
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#B3BAAA" }
            GradientStop { position: 1.0; color: "#7F8A77" }
        }
        Rectangle {
            width: parent.width * 0.42
            height: parent.height * 0.28
            radius: height / 2
            x: parent.width * 0.18
            y: parent.height * 0.16
            color: "#44FFFFFF"
        }
    }
}
