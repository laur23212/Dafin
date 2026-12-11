import QtQuick
import Drift

// Zen Garden (Dafin Premium QML theme): the start screen, raked sand, slow ripples and river pebbles. Motion stops with Reduce motion on. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property real cx: root.width * 0.68
    readonly property real cy: root.height * 0.58
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#F7F7F2" }
        GradientStop { position: 1.0; color: Theme.appBackground }
    }

    // Raked sand: long, faint, gently curving lines.
    Repeater {
        model: Math.ceil(root.height / 16)
        delegate: Rectangle {
            required property int index
            x: -20
            y: index * 16
            width: root.width + 40
            height: 1
            color: "#14324A2A"
        }
    }

    // Ripples that open out from the stone and fade, one after another.
    Repeater {
        model: 4
        delegate: Rectangle {
            id: ring
            required property int index
            property real grow: 0
            width: 60 + ring.grow * Math.min(root.width, root.height) * 0.9
            height: width * 0.62
            radius: height / 2
            x: root.cx - width / 2
            y: root.cy - height / 2
            color: "transparent"
            border.width: 1.5
            border.color: "#4F7F5B"
            opacity: 0.45 * (1 - ring.grow)
            SequentialAnimation on grow {
                running: root.animated
                loops: Animation.Infinite
                PauseAnimation { duration: ring.index * 2000 }
                NumberAnimation { from: 0; to: 1; duration: 8000; easing.type: Easing.OutSine }
            }
        }
    }

    // The stone.
    Rectangle {
        width: 74
        height: 46
        radius: height / 2
        x: root.cx - width / 2
        y: root.cy - height / 2
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#9DA596" }
            GradientStop { position: 1.0; color: "#6E7867" }
        }
        Rectangle {
            width: parent.width * 0.4
            height: parent.height * 0.25
            radius: height / 2
            x: parent.width * 0.18
            y: parent.height * 0.18
            color: "#33FFFFFF"
        }
    }

    // A leaf that drifts across now and then.
    Rectangle {
        id: leaf
        width: 16
        height: 8
        radius: 4
        color: "#86A86E"
        property real travel: 0
        x: -30 + leaf.travel * (root.width + 60)
        y: root.height * 0.25 + Math.sin(leaf.travel * 12) * 18
        rotation: leaf.travel * 540
        SequentialAnimation on travel {
            running: root.animated
            loops: Animation.Infinite
            PauseAnimation { duration: 3000 }
            NumberAnimation { from: 0; to: 1; duration: 16000; easing.type: Easing.InOutSine }
            PauseAnimation { duration: 9000 }
        }
    }
}
