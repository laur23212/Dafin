import QtQuick
import Drift

// Sakura Bloom (Dafin Premium QML theme): the slider handle. Visual only: no input, network or files.
Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    // Pink halo while hovering or dragging.
    Rectangle {
        anchors.centerIn: parent
        width: parent.width + 10
        height: width
        radius: width / 2
        color: Theme.primary
        opacity: root.pressed ? 0.26 : (root.hovered ? 0.14 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "#FFFFFF"
        border.width: 2
        border.color: Theme.primary
    }

    // A small heart: a turned square and two circles.
    Item {
        id: heart
        anchors.centerIn: parent
        width: parent.width * 0.46
        height: width
        scale: root.pressed ? 1.25 : 1.0
        Behavior on scale {
            NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutBack; easing.overshoot: 3 }
        }
        Rectangle {
            width: heart.width * 0.62
            height: width
            x: (heart.width - width) / 2
            y: heart.height * 0.34
            rotation: 45
            color: Theme.primary
        }
        Rectangle {
            width: heart.width * 0.56
            height: width
            radius: width / 2
            x: heart.width * 0.02
            y: heart.height * 0.12
            color: Theme.primary
        }
        Rectangle {
            width: heart.width * 0.56
            height: width
            radius: width / 2
            x: heart.width * 0.42
            y: heart.height * 0.12
            color: Theme.primary
        }
    }
}
