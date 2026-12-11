import QtQuick
import Drift

// Executive (Dafin Premium QML theme): the start screen, crisp corners, hairlines and calm, measured motion. Motion stops with Reduce motion on. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    color: Theme.appBackground

    // A fine drafting grid.
    Repeater {
        model: Math.ceil(root.width / 48) + 1
        delegate: Rectangle {
            required property int index
            x: index * 48
            width: 1
            height: root.height
            color: index % 4 === 0 ? "#141E3A8A" : "#0A1E3A8A"
        }
    }
    Repeater {
        model: Math.ceil(root.height / 48) + 1
        delegate: Rectangle {
            required property int index
            y: index * 48
            height: 1
            width: root.width
            color: index % 4 === 0 ? "#141E3A8A" : "#0A1E3A8A"
        }
    }

    // A slow band of light that crosses the grid.
    Rectangle {
        id: band
        width: root.width * 0.35
        height: root.height * 2
        y: -root.height * 0.5
        rotation: 18
        x: -width
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#00FFFFFF" }
            GradientStop { position: 0.5; color: "#B3FFFFFF" }
            GradientStop { position: 1.0; color: "#00FFFFFF" }
        }
        SequentialAnimation on x {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { from: -band.width * 1.5; to: root.width + band.width; duration: 9000; easing.type: Easing.InOutSine }
            PauseAnimation { duration: 4000 }
        }
    }

    // A navy rule along the top, the one bold line on the page.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 3
        color: Theme.primary
    }
}
