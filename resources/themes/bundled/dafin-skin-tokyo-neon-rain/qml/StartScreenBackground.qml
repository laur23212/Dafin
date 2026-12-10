import QtQuick
import Drift

// Tokyo Neon Rain: the start screen backdrop (New project / Open). Visual only: no input, network or
// files. Motion stops with Reduce motion on (animation durations 0).
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#0A0A1C" }
        GradientStop { position: 1.0; color: "#06060D" }
    }

    // The glow of the city on the clouds.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: root.height * 0.4
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00FF2E88" }
            GradientStop { position: 1.0; color: "#38FF2E88" }
        }
    }

    // Skyline with neon roof lines and a few lit windows.
    Repeater {
        model: Math.min(60, Math.ceil(root.width / 46))
        delegate: Rectangle {
            id: tower
            required property int index
            readonly property real r1: Math.abs(Math.sin(index * 12.9898) * 43758.5453) % 1
            x: index * 46
            width: 47
            height: 50 + r1 * 140
            y: root.height - height
            color: "#0B0B1C"
            Rectangle {
                width: parent.width
                height: 1
                color: tower.index % 3 === 0 ? "#FF2E88" : (tower.index % 3 === 1 ? "#00E5FF" : "#2A2A52")
                opacity: 0.85
            }
            Repeater {
                model: 6
                delegate: Rectangle {
                    required property int index
                    readonly property real lit: Math.abs(Math.sin((tower.index * 7 + index) * 78.233) * 12543.1234) % 1
                    x: 8 + (index % 3) * 12
                    y: 12 + Math.floor(index / 3) * 16
                    width: 5
                    height: 7
                    color: "#FFD36B"
                    opacity: lit > 0.55 ? 0.8 : 0
                }
            }
        }
    }

    // Rain.
    Repeater {
        model: 44
        delegate: Rectangle {
            id: drop
            required property int index
            readonly property real r1: Math.abs(Math.sin(index * 12.9898) * 43758.5453) % 1
            x: r1 * root.width
            y: r1 * root.height
            width: 1
            height: 26 + (index * 13) % 40
            rotation: 12
            color: "#00E5FF"
            opacity: 0.22
            SequentialAnimation on y {
                running: root.animated
                loops: Animation.Infinite
                PauseAnimation { duration: (drop.index * 211) % 900 }
                NumberAnimation { from: -drop.height; to: root.height; duration: 1100 + (drop.index * 131) % 1100 }
            }
        }
    }

}
