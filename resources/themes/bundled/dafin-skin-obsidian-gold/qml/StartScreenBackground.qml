import QtQuick
import Drift

// Obsidian Gold: the start screen backdrop (New project / Open). Visual only: no input, network or
// files. Motion stops with Reduce motion on (animation durations 0).
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#101014" }
        GradientStop { position: 1.0; color: "#050506" }
    }

    // Fine vertical lines, like pinstripe cloth.
    Repeater {
        model: Math.ceil(root.width / 36)
        delegate: Rectangle {
            required property int index
            x: index * 36
            width: 1
            height: root.height
            color: Theme.primary
            opacity: 0.035
        }
    }

    // A warm glow behind the title.
    Rectangle {
        width: root.width * 0.7
        height: root.height * 0.6
        x: (root.width - width) / 2
        y: -height * 0.5
        radius: width / 2
        opacity: 0.16
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.primary }
            GradientStop { position: 1.0; color: Qt.alpha(Theme.primary, 0) }
        }
    }

    // A double gold frame with a diamond at each corner.
    Rectangle {
        anchors.fill: parent
        anchors.margins: 14
        color: "transparent"
        border.width: 1
        border.color: Qt.alpha(Theme.primary, 0.45)
    }
    Rectangle {
        anchors.fill: parent
        anchors.margins: 20
        color: "transparent"
        border.width: 1
        border.color: Qt.alpha(Theme.primary, 0.2)
    }
    Repeater {
        model: 4
        delegate: Rectangle {
            required property int index
            width: 9
            height: 9
            rotation: 45
            color: Theme.primary
            x: (index % 2 === 0 ? 14 : root.width - 14) - width / 2
            y: (index < 2 ? 14 : root.height - 14) - height / 2
        }
    }

}
