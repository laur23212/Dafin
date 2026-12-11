import QtQuick
import Drift

// Neon Drive (Dafin Premium QML theme): the start screen, a racing neon grid, a striped sun and glowing tubes. Motion stops with Reduce motion on. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property real horizon: root.height * 0.58
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#07041A" }
        GradientStop { position: 0.58; color: "#2A0B3D" }
        GradientStop { position: 0.581; color: "#0B0620" }
        GradientStop { position: 1.0; color: "#05030F" }
    }

    // Stars.
    Repeater {
        model: 60
        delegate: Rectangle {
            id: star
            required property int index
            readonly property real r1: Math.abs(Math.sin(index * 12.9898 + 1.9) * 43758.5453) % 1
            readonly property real r2: Math.abs(Math.sin(index * 78.233 + 1.9) * 12543.1234) % 1
            x: star.r1 * root.width
            y: star.r2 * root.horizon * 0.85
            width: star.index % 9 === 0 ? 2 : 1
            height: width
            color: "#FFFFFF"
            opacity: 0.3 + star.r2 * 0.5
        }
    }

    // The sun, cut by bands.
    Item {
        id: sun
        width: Math.min(root.width, root.height) * 0.42
        height: width
        x: (root.width - width) / 2
        y: root.horizon - height * 0.62
        Rectangle {
            anchors.fill: parent
            radius: width / 2
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#FFE36E" }
                GradientStop { position: 0.55; color: "#FF7AA8" }
                GradientStop { position: 1.0; color: "#C2338F" }
            }
        }
        Repeater {
            model: 6
            delegate: Rectangle {
                required property int index
                width: sun.width
                height: 2 + index * 1.4
                y: sun.height * 0.5 + index * sun.height * 0.08
                color: "#2A0B3D"
            }
        }
        SequentialAnimation on opacity {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { from: 0.88; to: 1.0; duration: 2600; easing.type: Easing.InOutSine }
            NumberAnimation { from: 1.0; to: 0.88; duration: 2600; easing.type: Easing.InOutSine }
        }
    }

    // The floor grid: verticals fan out from the vanishing point, horizontals race toward you.
    Item {
        id: floor
        x: 0
        y: root.horizon
        width: root.width
        height: root.height - root.horizon
        clip: true
        Repeater {
            model: 23
            delegate: Rectangle {
                required property int index
                readonly property real spread: (index - 11) / 11
                width: 1.5
                height: floor.height * 1.5
                x: floor.width / 2 + spread * floor.width * 0.25
                y: 0
                transformOrigin: Item.Top
                rotation: -spread * 62
                color: "#C026E0FF"
            }
        }
        property real phase: 0
        Repeater {
            model: 10
            delegate: Rectangle {
                required property int index
                readonly property real t: (index + floor.phase) / 10
                width: floor.width
                height: 1 + t * 2
                y: floor.height * t * t
                color: "#FF3DAE"
                opacity: 0.25 + t * 0.75
            }
        }
        NumberAnimation on phase {
            running: root.animated
            loops: Animation.Infinite
            from: 0
            to: 1
            duration: 900
        }
    }

    // The horizon glows.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        y: root.horizon - 1
        height: 2
        color: "#FF3DAE"
    }
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        y: root.horizon - 24
        height: 48
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00FF3DAE" }
            GradientStop { position: 0.5; color: "#44FF3DAE" }
            GradientStop { position: 1.0; color: "#00FF3DAE" }
        }
    }
}
