import QtQuick
import Drift

// Sakura Bloom (Dafin Premium QML theme): the start screen, soft pink cards, falling petals and little hearts. Motion stops with Reduce motion on. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#FFF8FB" }
        GradientStop { position: 1.0; color: Theme.appBackground }
    }

    // Three soft blossoms of light that breathe slowly.
    Repeater {
        model: 3
        delegate: Rectangle {
            id: bloom
            required property int index
            width: Math.min(root.width, root.height) * (0.75 - index * 0.15)
            height: width
            radius: width / 2
            x: index === 0 ? -width * 0.3 : (index === 1 ? root.width - width * 0.65 : root.width * 0.35)
            y: index === 0 ? -height * 0.35 : (index === 1 ? root.height - height * 0.6 : root.height * 0.55)
            color: index === 1 ? "#FFE0EC" : "#FFD1E3"
            opacity: 0.55
            SequentialAnimation on scale {
                running: root.animated
                loops: Animation.Infinite
                NumberAnimation { from: 0.94; to: 1.06; duration: 5200 + bloom.index * 900; easing.type: Easing.InOutSine }
                NumberAnimation { from: 1.06; to: 0.94; duration: 5200 + bloom.index * 900; easing.type: Easing.InOutSine }
            }
        }
    }

    // Petals that drift down, sway and turn.
    Repeater {
        model: 36
        delegate: Item {
            id: petal
            required property int index
            readonly property real r1: Math.abs(Math.sin(index * 12.9898 + 3.1) * 43758.5453) % 1
            readonly property real r2: Math.abs(Math.sin(index * 78.233 + 3.1) * 12543.1234) % 1
            readonly property real r3: Math.abs(Math.sin(index * 39.425 + 3.1) * 24634.6345) % 1
            property real fall: 0
            property real sway: 0
            width: 9 + petal.r3 * 9
            height: width * 0.66
            x: petal.r1 * root.width + petal.sway
            y: -30 + petal.fall
            Rectangle {
                anchors.fill: parent
                radius: height / 2
                color: petal.index % 3 === 0 ? "#F59CBD" : (petal.index % 3 === 1 ? "#FBC3D6" : "#EF7FAA")
                opacity: 0.85
            }
            // The notch at the tip of a cherry petal.
            Rectangle {
                width: parent.height * 0.42
                height: width
                radius: width / 2
                x: parent.width - width * 0.6
                y: (parent.height - height) / 2
                color: "#FFF6FA"
            }
            SequentialAnimation on fall {
                running: root.animated
                loops: Animation.Infinite
                PauseAnimation { duration: petal.r2 * 9000 }
                NumberAnimation { from: 0; to: root.height + 60; duration: 9000 + petal.r3 * 7000; easing.type: Easing.Linear }
            }
            SequentialAnimation on sway {
                running: root.animated
                loops: Animation.Infinite
                NumberAnimation { from: -24; to: 24; duration: 2600 + petal.r1 * 1800; easing.type: Easing.InOutSine }
                NumberAnimation { from: 24; to: -24; duration: 2600 + petal.r1 * 1800; easing.type: Easing.InOutSine }
            }
            RotationAnimation on rotation {
                running: root.animated
                loops: Animation.Infinite
                from: 0
                to: petal.index % 2 === 0 ? 360 : -360
                duration: 5000 + petal.r2 * 5000
            }
        }
    }
}
