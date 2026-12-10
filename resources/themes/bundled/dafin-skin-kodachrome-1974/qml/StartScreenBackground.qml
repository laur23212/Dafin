import QtQuick
import Drift

// Kodachrome 1974: the start screen backdrop (New project / Open). Visual only: no input, network or
// files. Motion stops with Reduce motion on (animation durations 0).
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#F1E3C3" }
        GradientStop { position: 1.0; color: "#DCC795" }
    }

    // A warm light leak that slowly breathes.
    Rectangle {
        id: leak
        x: -width * 0.3
        y: -height * 0.35
        width: root.width * 0.7
        height: width
        radius: width / 2
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#66FF8A3D" }
            GradientStop { position: 1.0; color: "#00FF8A3D" }
        }
        SequentialAnimation on opacity {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { from: 0.55; to: 1.0; duration: 4200; easing.type: Easing.InOutSine }
            NumberAnimation { from: 1.0; to: 0.55; duration: 4200; easing.type: Easing.InOutSine }
        }
    }

    // Film grain.
    Repeater {
        model: 170
        delegate: Rectangle {
            required property int index
            x: (Math.abs(Math.sin(index * 12.9898) * 43758.5453) % 1) * root.width
            y: (Math.abs(Math.sin(index * 78.233) * 12543.1234) % 1) * root.height
            width: 2
            height: 2
            color: "#3B2A17"
            opacity: 0.05 + (index % 4) * 0.025
        }
    }

    // Warm vignette.
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00000000" }
            GradientStop { position: 0.7; color: "#00000000" }
            GradientStop { position: 1.0; color: "#443B2A17" }
        }
    }

    // The film itself: a strip with sprocket holes down each side.
    Rectangle {
        x: 0
        width: 30
        height: root.height
        color: "#2A1D10"
        Item {
            anchors.fill: parent
            clip: true
        Repeater {
            model: Math.ceil(root.height / 28)
            delegate: Rectangle {
                required property int index
                x: 8
                y: index * 28 + 9
                width: 14
                height: 10
                radius: 2
                color: "#E6D5B3"
            }
        }
        }
    }
    Rectangle {
        x: root.width - 30
        width: 30
        height: root.height
        color: "#2A1D10"
        Item {
            anchors.fill: parent
            clip: true
        Repeater {
            model: Math.ceil(root.height / 28)
            delegate: Rectangle {
                required property int index
                x: 8
                y: index * 28 + 9
                width: 14
                height: 10
                radius: 2
                color: "#E6D5B3"
            }
        }
        }
    }

}
