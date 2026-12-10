import QtQuick
import Drift

// Vaporwave Sunset: the start screen backdrop (New project / Open). Visual only: no input, network or
// files. Motion stops with Reduce motion on (animation durations 0).
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property real horizon: height * 0.58
    readonly property real sunSize: Math.min(width * 0.3, height * 0.5)

    gradient: Gradient {
        GradientStop { position: 0.0; color: "#0F0626" }
        GradientStop { position: 0.4; color: "#3A0F5C" }
        GradientStop { position: 0.58; color: "#D2399E" }
        GradientStop { position: 0.58; color: "#1B0836" }
        GradientStop { position: 1.0; color: "#12052A" }
    }

    Repeater {
        model: 60
        delegate: Rectangle {
            required property int index
            readonly property real r1: Math.abs(Math.sin(index * 12.9898 + 3.7) * 43758.5453) % 1
            readonly property real r2: Math.abs(Math.sin(index * 78.233 + 3.7) * 12543.1234) % 1
            readonly property real base: 0.25 + (index % 5) * 0.14
            x: r1 * root.width
            y: r2 * root.height * 0.4
            width: index % 7 === 0 ? 2.5 : 1.5
            height: width
            radius: width / 2
            color: "#FFFFFF"
            opacity: base
            SequentialAnimation on opacity {
                running: root.animated && index % 5 === 0
                loops: Animation.Infinite
                NumberAnimation { to: 0.08; duration: 1300 + (index * 37) % 1500; easing.type: Easing.InOutSine }
                NumberAnimation { to: base; duration: 1300 + (index * 53) % 1500; easing.type: Easing.InOutSine }
            }
        }
    }

    // The sun, cut by stripes that grow toward the horizon.
    Rectangle {
        id: sun
        width: root.sunSize
        height: width
        radius: width / 2
        x: (root.width - width) / 2
        y: root.horizon - height * 0.62
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#FFE56B" }
            GradientStop { position: 1.0; color: "#FF3FA4" }
        }
        Repeater {
            model: 5
            delegate: Rectangle {
                required property int index
                width: sun.width
                y: sun.height * (0.3 + index * 0.065)
                height: 2 + index * 1.5
                color: "#A92D8B"
            }
        }
    }

    // The floor: a perspective grid that slowly rolls toward you.
    Item {
        id: ground
        y: root.horizon
        width: root.width
        height: root.height - root.horizon
        clip: true
        property real phase: 0

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#1B0836" }
                GradientStop { position: 1.0; color: "#12052A" }
            }
        }
        NumberAnimation on phase {
            running: root.animated
            loops: Animation.Infinite
            from: 0
            to: 1
            duration: 3500
        }
        Repeater {
            model: 9
            delegate: Rectangle {
                required property int index
                readonly property real t: (index + ground.phase) / 9
                y: ground.height * t * t
                width: ground.width
                height: 1.5
                color: "#FF4FD8"
                opacity: 0.55
            }
        }
        Repeater {
            model: 19
            delegate: Rectangle {
                required property int index
                readonly property real dx: (index - 9) * root.width * 0.085
                x: ground.width / 2
                y: 0
                width: 1.5
                height: Math.sqrt(ground.height * ground.height + dx * dx)
                transformOrigin: Item.Top
                rotation: -Math.atan2(dx, ground.height) * 180 / Math.PI
                color: "#2CE6F5"
                opacity: 0.5
            }
        }
    }

}
