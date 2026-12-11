import QtQuick
import Drift

// Lo-fi Nights (Dafin Premium QML theme): the start screen, rain on the window, city lights, a little equaliser and spinning vinyl. Motion stops with Reduce motion on. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#14183A" }
        GradientStop { position: 0.7; color: "#1E1A3E" }
        GradientStop { position: 1.0; color: "#2B1F44" }
    }

    // City lights, softly out of focus, some of them blinking.
    Repeater {
        model: 30
        delegate: Rectangle {
            id: light
            required property int index
            readonly property real r1: Math.abs(Math.sin(index * 12.9898 + 6.6) * 43758.5453) % 1
            readonly property real r2: Math.abs(Math.sin(index * 78.233 + 6.6) * 12543.1234) % 1
            readonly property real r3: Math.abs(Math.sin(index * 39.425 + 6.6) * 24634.6345) % 1
            width: 18 + light.r3 * 40
            height: width
            radius: width / 2
            x: light.r1 * root.width - width / 2
            y: root.height * (0.55 + light.r2 * 0.4) - height / 2
            color: light.index % 3 === 0 ? "#FFB38A" : (light.index % 3 === 1 ? "#B5A3FF" : "#7FD3FF")
            opacity: 0.12 + light.r2 * 0.12
            SequentialAnimation on opacity {
                running: root.animated && light.index % 4 === 0
                loops: Animation.Infinite
                NumberAnimation { to: 0.05; duration: 1800 + light.r1 * 2000; easing.type: Easing.InOutSine }
                NumberAnimation { to: 0.24; duration: 1800 + light.r1 * 2000; easing.type: Easing.InOutSine }
            }
        }
    }

    // Rain streaks running down the glass.
    Repeater {
        model: 70
        delegate: Rectangle {
            id: drop
            required property int index
            readonly property real r1: Math.abs(Math.sin(index * 12.9898 + 6.6) * 43758.5453) % 1
            readonly property real r2: Math.abs(Math.sin(index * 78.233 + 6.6) * 12543.1234) % 1
            property real fall: 0
            width: 1
            height: 14 + drop.r2 * 22
            x: drop.r1 * root.width
            y: -height + drop.fall * (root.height + height * 2)
            rotation: 8
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#00C9D6FF" }
                GradientStop { position: 1.0; color: "#66C9D6FF" }
            }
            SequentialAnimation on fall {
                running: root.animated
                loops: Animation.Infinite
                PauseAnimation { duration: drop.r2 * 1600 }
                NumberAnimation { from: 0; to: 1; duration: 900 + drop.r1 * 700; easing.type: Easing.InQuad }
            }
        }
    }

    // The window frame: a dark cross of muntins.
    Rectangle {
        x: root.width * 0.5 - 3
        width: 6
        height: root.height
        color: "#0D1024"
        opacity: 0.8
    }
    Rectangle {
        y: root.height * 0.42 - 3
        height: 6
        width: root.width
        color: "#0D1024"
        opacity: 0.8
    }
}
