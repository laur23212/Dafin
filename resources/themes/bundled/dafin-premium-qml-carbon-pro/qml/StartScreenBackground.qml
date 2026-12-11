import QtQuick
import Drift

// Carbon Pro (Dafin Premium QML theme): the start screen, carbon weave, LED meters and fader caps. Motion stops with Reduce motion on. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.lighter(Theme.panelBackground, 1.12) }
        GradientStop { position: 1.0; color: Theme.appBackground }
    }

    // The weave: two sets of fine diagonal lines.
    Item {
        anchors.fill: parent
        opacity: 0.5
        Repeater {
            model: Math.ceil((root.width + root.height) / 14)
            delegate: Rectangle {
                required property int index
                x: index * 14 - root.height
                y: -root.height * 0.25
                width: 2
                height: root.height * 1.6
                rotation: 45
                color: "#08FFFFFF"
            }
        }
        Repeater {
            model: Math.ceil((root.width + root.height) / 14)
            delegate: Rectangle {
                required property int index
                x: index * 14 - root.height
                y: -root.height * 0.25
                width: 2
                height: root.height * 1.6
                rotation: -45
                color: "#06FFFFFF"
            }
        }
    }

    // A blue glow that rises from the bottom edge and settles.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: root.height * 0.45
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#003D8BFF" }
            GradientStop { position: 1.0; color: "#223D8BFF" }
        }
        SequentialAnimation on opacity {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { from: 0.6; to: 1.0; duration: 4200; easing.type: Easing.InOutSine }
            NumberAnimation { from: 1.0; to: 0.6; duration: 4200; easing.type: Easing.InOutSine }
        }
    }

    // A thin scan line that passes down the screen now and then.
    Rectangle {
        id: scan
        anchors.left: parent.left
        anchors.right: parent.right
        height: 1
        y: -2
        color: "#553D8BFF"
        SequentialAnimation on y {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { from: -2; to: root.height + 2; duration: 6000; easing.type: Easing.InOutQuad }
            PauseAnimation { duration: 5000 }
        }
    }
}
