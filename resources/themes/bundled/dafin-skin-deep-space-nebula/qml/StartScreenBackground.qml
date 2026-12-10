import QtQuick
import Drift

// Deep Space Nebula: the start screen backdrop (New project / Open). Visual only: no input, network or
// files. Motion stops with Reduce motion on (animation durations 0).
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#060818" }
        GradientStop { position: 1.0; color: "#02030A" }
    }

    Repeater {
        model: [{ c: "#8B7BFF", c0: "#008B7BFF", sx: 0.2, sy: 0.25, s: 0.6 }, { c: "#FF7BC8", c0: "#00FF7BC8", sx: 0.82, sy: 0.3, s: 0.45 }, { c: "#3E78C4", c0: "#003E78C4", sx: 0.5, sy: 0.95, s: 0.55 }]
        delegate: Rectangle {
            required property var modelData
            required property int index
            property real drift: 0
            width: Math.min(root.width, root.height) * modelData.s * 1.3
            height: width
            radius: width / 2
            x: root.width * modelData.sx - width / 2 + drift
            y: root.height * modelData.sy - height / 2 - drift * 0.6
            opacity: 0.3
            gradient: Gradient {
                GradientStop { position: 0.0; color: modelData.c }
                GradientStop { position: 1.0; color: modelData.c0 }
            }
            SequentialAnimation on drift {
                running: root.animated
                loops: Animation.Infinite
                NumberAnimation { from: -24; to: 24; duration: 9000 + index * 2300; easing.type: Easing.InOutSine }
                NumberAnimation { from: 24; to: -24; duration: 9000 + index * 2300; easing.type: Easing.InOutSine }
            }
        }
    }
    Repeater {
        model: 130
        delegate: Rectangle {
            required property int index
            readonly property real r1: Math.abs(Math.sin(index * 12.9898 + 1.3) * 43758.5453) % 1
            readonly property real r2: Math.abs(Math.sin(index * 78.233 + 1.3) * 12543.1234) % 1
            readonly property real base: 0.25 + (index % 5) * 0.14
            x: r1 * root.width
            y: r2 * root.height * 1.0
            width: index % 7 === 0 ? 2.5 : 1.5
            height: width
            radius: width / 2
            color: "#FFFFFF"
            opacity: base
            SequentialAnimation on opacity {
                running: root.animated && index % 8 === 0
                loops: Animation.Infinite
                NumberAnimation { to: 0.08; duration: 1300 + (index * 37) % 1500; easing.type: Easing.InOutSine }
                NumberAnimation { to: base; duration: 1300 + (index * 53) % 1500; easing.type: Easing.InOutSine }
            }
        }
    }

    // An occasional shooting star.
    Rectangle {
        id: comet
        width: 90
        height: 1.5
        rotation: 22
        opacity: 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#00FFFFFF" }
            GradientStop { position: 1.0; color: "#FFFFFFFF" }
        }
        SequentialAnimation {
            running: root.animated
            loops: Animation.Infinite
            PauseAnimation { duration: 6500 }
            ScriptAction { script: { comet.x = root.width * 0.15; comet.y = root.height * 0.1 } }
            ParallelAnimation {
                NumberAnimation { target: comet; property: "x"; to: root.width * 0.6; duration: 900 }
                NumberAnimation { target: comet; property: "y"; to: root.height * 0.1 + root.width * 0.45 * Math.tan(22 * Math.PI / 180); duration: 900 }
                SequentialAnimation {
                    NumberAnimation { target: comet; property: "opacity"; to: 1; duration: 150 }
                    NumberAnimation { target: comet; property: "opacity"; to: 0; duration: 750 }
                }
            }
        }
    }

}
