import QtQuick
import Drift

// Chroma RGB (Dafin Premium QML theme): the start screen, colour that cycles through the rainbow, like a lit keyboard. Motion stops with Reduce motion on. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    property real hue: 0
    clip: true
    color: "#07080B"

    NumberAnimation on hue {
        running: root.animated
        loops: Animation.Infinite
        from: 0
        to: 1
        duration: 8000
    }

    // A wave of colour that rolls across the bottom, like a lit keyboard.
    Row {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.height * 0.08
        anchors.leftMargin: root.width * 0.06
        spacing: 6
        Repeater {
            model: Math.max(1, Math.floor(root.width * 0.88 / 34))
            delegate: Rectangle {
                required property int index
                width: 28
                height: 28
                radius: 5
                color: Qt.hsla((root.hue + index * 0.03) % 1, 0.9, 0.55, 1)
                opacity: 0.85
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 3
                    radius: 3
                    color: "#0C0E12"
                    opacity: 0.85
                }
            }
        }
    }

    // A ring of colour, slowly turning.
    Item {
        id: halo
        width: Math.min(root.width, root.height) * 0.6
        height: width
        x: (root.width - width) / 2
        y: root.height * 0.38 - height / 2
        Repeater {
            model: 36
            delegate: Rectangle {
                required property int index
                width: 6
                height: halo.height * 0.1
                radius: 3
                x: halo.width / 2 - width / 2
                y: 0
                transformOrigin: Item.Bottom
                transform: Rotation { origin.x: 3; origin.y: halo.height / 2; angle: index * 10 }
                color: Qt.hsla((root.hue + index / 36) % 1, 0.9, 0.58, 1)
                opacity: 0.75
            }
        }
        RotationAnimation on rotation {
            running: root.animated
            loops: Animation.Infinite
            from: 0
            to: 360
            duration: 30000
        }
    }

    // Glow under the ring.
    Rectangle {
        width: halo.width * 0.6
        height: width
        radius: width / 2
        x: (root.width - width) / 2
        y: halo.y + (halo.height - height) / 2
        color: Qt.hsla(root.hue, 0.9, 0.5, 1)
        opacity: 0.08
    }
}
