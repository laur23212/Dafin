import QtQuick
import Drift

// Frutiger Aero Skies: the start screen backdrop (New project / Open). Visual only: no input, network or
// files. Motion stops with Reduce motion on (animation durations 0).
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#4FB3EA" }
        GradientStop { position: 0.55; color: "#A9DDF6" }
        GradientStop { position: 1.0; color: "#E3F5FF" }
    }

    // Sun glow.
    Rectangle {
        width: root.width * 0.5
        height: width
        radius: width / 2
        x: root.width * 0.62
        y: -height * 0.45
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#CCFFFFFF" }
            GradientStop { position: 1.0; color: "#00FFFFFF" }
        }
    }

    // Slow clouds.
    Repeater {
        model: 3
        delegate: Item {
            id: cloud
            required property int index
            readonly property real baseX: root.width * (0.06 + index * 0.33)
            x: baseX
            y: root.height * (0.08 + index * 0.12)
            width: 220
            height: 60
            Rectangle { x: 0; y: 20; width: 220; height: 40; radius: 20; color: "#E8FFFFFF" }
            Rectangle { x: 30; y: 0; width: 90; height: 60; radius: 30; color: "#E8FFFFFF" }
            Rectangle { x: 100; y: 8; width: 80; height: 50; radius: 25; color: "#E8FFFFFF" }
            SequentialAnimation on x {
                running: root.animated
                loops: Animation.Infinite
                NumberAnimation { to: cloud.baseX + 46; duration: 9000 + cloud.index * 2500; easing.type: Easing.InOutSine }
                NumberAnimation { to: cloud.baseX; duration: 9000 + cloud.index * 2500; easing.type: Easing.InOutSine }
            }
        }
    }

    // Rolling green hills.
    Rectangle {
        width: root.width * 1.1
        height: width
        radius: width / 2
        x: -root.width * 0.3
        y: root.height * 0.84
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#8EE46A" }
            GradientStop { position: 0.2; color: "#4DB438" }
            GradientStop { position: 1.0; color: "#2E8A22" }
        }
    }
    Rectangle {
        width: root.width * 0.9
        height: width
        radius: width / 2
        x: root.width * 0.4
        y: root.height * 0.9
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#A6EE80" }
            GradientStop { position: 0.2; color: "#5CC444" }
            GradientStop { position: 1.0; color: "#2E8A22" }
        }
    }

    // Soap bubbles drifting up and down.
    Repeater {
        model: 8
        delegate: Rectangle {
            id: bubble
            required property int index
            readonly property real size: 26 + (index * 19) % 46
            readonly property real baseY: root.height * (0.18 + ((index * 37) % 60) / 100)
            property real bob: 0
            width: size
            height: size
            radius: size / 2
            x: root.width * ((index * 0.137 + 0.06) % 0.96)
            y: baseY + bob
            color: "#22FFFFFF"
            border.width: 1.5
            border.color: "#99FFFFFF"
            Rectangle {
                x: parent.width * 0.2
                y: parent.height * 0.14
                width: parent.width * 0.32
                height: parent.height * 0.18
                radius: height / 2
                rotation: -30
                color: "#CCFFFFFF"
            }
            SequentialAnimation on bob {
                running: root.animated
                loops: Animation.Infinite
                NumberAnimation { from: -12; to: 12; duration: 3200 + bubble.index * 410; easing.type: Easing.InOutSine }
                NumberAnimation { from: 12; to: -12; duration: 3200 + bubble.index * 410; easing.type: Easing.InOutSine }
            }
        }
    }

}
