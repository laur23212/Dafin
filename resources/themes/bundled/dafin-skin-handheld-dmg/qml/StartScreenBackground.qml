import QtQuick
import Drift

// Handheld DMG: the start screen backdrop (New project / Open). Visual only: no input, network or
// files. Motion stops with Reduce motion on (animation durations 0).
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    color: "#8BAC0F"
    readonly property int step: 16

    // Faint LCD rows.
    Repeater {
        model: Math.min(240, Math.ceil(root.height / 4))
        delegate: Rectangle {
            required property int index
            y: index * 4
            width: root.width
            height: 1
            color: "#306230"
            opacity: 0.07
        }
    }

    // The two bezel stripes and a power light.
    Rectangle { x: 24; y: 22; width: Math.min(root.width * 0.3, 280); height: 3; color: "#8B2252" }
    Rectangle { x: 24; y: 29; width: Math.min(root.width * 0.3, 280); height: 3; color: "#2A3A8F" }
    Rectangle {
        id: led
        x: 24
        y: 42
        width: 8
        height: 8
        radius: 4
        color: "#C0392B"
        SequentialAnimation on opacity {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { to: 0.35; duration: 900 }
            NumberAnimation { to: 1.0; duration: 900 }
        }
    }

    // Falling blocks, one whole step at a time.
    Repeater {
        model: 8
        delegate: Item {
            id: piece
            required property int index
            property int tick: (index * 5) % 20
            readonly property int rows: Math.max(1, Math.ceil(root.height / root.step) + 6)
            x: Math.round((root.width * ((index * 0.139 + 0.04) % 0.92)) / root.step) * root.step
            y: ((tick % rows) - 4) * root.step
            opacity: 0.32
            Rectangle { x: 0; y: 0; width: root.step; height: root.step; color: "#306230" }
            Rectangle { x: root.step; y: 0; width: root.step; height: root.step; color: "#306230" }
            Rectangle { x: 0; y: root.step; width: root.step; height: root.step; color: "#0F380F" }
            Rectangle { x: index % 2 === 0 ? root.step : -root.step; y: root.step; width: root.step; height: root.step; color: "#0F380F" }
            Timer {
                interval: 380 + piece.index * 45
                repeat: true
                running: root.animated
                onTriggered: piece.tick = piece.tick + 1
            }
        }
    }

    // A thick console-screen frame.
    Rectangle {
        anchors.fill: parent
        anchors.margins: 8
        color: "transparent"
        border.width: 4
        border.color: "#306230"
    }

}
