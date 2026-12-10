import QtQuick
import Drift

// Trinitron Broadcast: the start screen backdrop (New project / Open). Visual only: no input, network or
// files. Motion stops with Reduce motion on (animation durations 0).
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#10151B" }
        GradientStop { position: 1.0; color: "#06080A" }
    }

    // Scan lines.
    Repeater {
        model: Math.min(320, Math.ceil(root.height / 3))
        delegate: Rectangle {
            required property int index
            y: index * 3 + 1
            width: root.width
            height: 1
            color: "#000000"
            opacity: 0.2
        }
    }

    // The slow bright band of a badly tuned set.
    Rectangle {
        id: hum
        width: root.width
        height: 90
        y: -height
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00FFFFFF" }
            GradientStop { position: 0.5; color: "#12FFFFFF" }
            GradientStop { position: 1.0; color: "#00FFFFFF" }
        }
        SequentialAnimation on y {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { from: -hum.height; to: root.height; duration: 7000 }
            PauseAnimation { duration: 1500 }
        }
    }

    // Dark corners of the tube.
    Rectangle {
        anchors.left: parent.left
        width: root.width * 0.12
        height: root.height
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#99000000" }
            GradientStop { position: 1.0; color: "#00000000" }
        }
    }
    Rectangle {
        anchors.right: parent.right
        width: root.width * 0.12
        height: root.height
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#00000000" }
            GradientStop { position: 1.0; color: "#99000000" }
        }
    }
    Row {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 8
        Repeater {
            model: ["#C8C8C8", "#C8C800", "#00C8C8", "#00C800", "#C800C8", "#C80000", "#0000C8"]
            delegate: Rectangle {
                required property string modelData
                width: root.width / 7
                height: parent.height
                color: modelData
                opacity: 0.75
            }
        }
    }

}
