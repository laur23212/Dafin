import QtQuick
import Drift

// Pastel Dream (Dafin Premium QML theme): the start screen, lavender and mint, floating bubbles and a pastel rainbow. Motion stops with Reduce motion on. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#F7F3FF" }
        GradientStop { position: 0.55; color: "#F1F7FF" }
        GradientStop { position: 1.0; color: "#EEFBF7" }
    }

    // Bubbles that rise and wobble, each a soft pastel.
    Repeater {
        model: 26
        delegate: Item {
            id: bubble
            required property int index
            readonly property real r1: Math.abs(Math.sin(index * 12.9898 + 7.7) * 43758.5453) % 1
            readonly property real r2: Math.abs(Math.sin(index * 78.233 + 7.7) * 12543.1234) % 1
            readonly property real r3: Math.abs(Math.sin(index * 39.425 + 7.7) * 24634.6345) % 1
            readonly property color tint: bubble.index % 4 === 0 ? "#B9A8FF" : (bubble.index % 4 === 1 ? "#9EE6D8"
                                         : (bubble.index % 4 === 2 ? "#FFC6E2" : "#A9D8FF"))
            property real rise: 0
            property real wobble: 0
            width: 14 + bubble.r3 * 46
            height: width
            x: bubble.r1 * root.width + bubble.wobble
            y: root.height + 10 - bubble.rise
            Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: Qt.rgba(bubble.tint.r, bubble.tint.g, bubble.tint.b, 0.28)
                border.width: 1.5
                border.color: Qt.rgba(bubble.tint.r, bubble.tint.g, bubble.tint.b, 0.75)
            }
            // The highlight that makes it a bubble.
            Rectangle {
                width: parent.width * 0.26
                height: width * 0.7
                radius: height / 2
                x: parent.width * 0.2
                y: parent.height * 0.18
                rotation: -30
                color: "#CCFFFFFF"
            }
            SequentialAnimation on rise {
                running: root.animated
                loops: Animation.Infinite
                PauseAnimation { duration: bubble.r2 * 7000 }
                NumberAnimation { from: 0; to: root.height + 80; duration: 11000 + bubble.r3 * 8000; easing.type: Easing.InOutQuad }
            }
            SequentialAnimation on wobble {
                running: root.animated
                loops: Animation.Infinite
                NumberAnimation { from: -14; to: 14; duration: 1900 + bubble.r1 * 1400; easing.type: Easing.InOutSine }
                NumberAnimation { from: 14; to: -14; duration: 1900 + bubble.r1 * 1400; easing.type: Easing.InOutSine }
            }
        }
    }
}
