import QtQuick
import Drift

// Glass Aurora: the start screen backdrop (New project / Open). Visual only: no input, network or
// files. Motion stops with Reduce motion on (animation durations 0).
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#0B1233" }
        GradientStop { position: 1.0; color: "#05081A" }
    }

    Repeater {
        model: [{ c: "#7C9CFF", c0: "#007C9CFF", sx: 0.18, sy: 0.22, s: 0.55 }, { c: "#B28CFF", c0: "#00B28CFF", sx: 0.78, sy: 0.38, s: 0.5 }, { c: "#5CF2C4", c0: "#005CF2C4", sx: 0.45, sy: 0.92, s: 0.5 }]
        delegate: Rectangle {
            required property var modelData
            required property int index
            property real drift: 0
            width: Math.min(root.width, root.height) * modelData.s * 1.3
            height: width
            radius: width / 2
            x: root.width * modelData.sx - width / 2 + drift
            y: root.height * modelData.sy - height / 2 - drift * 0.6
            opacity: 0.34
            gradient: Gradient {
                GradientStop { position: 0.0; color: modelData.c }
                GradientStop { position: 1.0; color: modelData.c0 }
            }
            SequentialAnimation on drift {
                running: root.animated
                loops: Animation.Infinite
                NumberAnimation { from: -30; to: 30; duration: 9000 + index * 2300; easing.type: Easing.InOutSine }
                NumberAnimation { from: 30; to: -30; duration: 9000 + index * 2300; easing.type: Easing.InOutSine }
            }
        }
    }

    // A thin glass highlight along the top edge.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        height: 1
        color: "#26FFFFFF"
    }

}
