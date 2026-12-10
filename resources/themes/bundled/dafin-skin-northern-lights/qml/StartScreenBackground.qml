import QtQuick
import Drift

// Northern Lights: the start screen backdrop (New project / Open). Visual only: no input, network or
// files. Motion stops with Reduce motion on (animation durations 0).
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#041018" }
        GradientStop { position: 1.0; color: "#02060C" }
    }

    Repeater {
        model: 80
        delegate: Rectangle {
            required property int index
            readonly property real r1: Math.abs(Math.sin(index * 12.9898 + 5.1) * 43758.5453) % 1
            readonly property real r2: Math.abs(Math.sin(index * 78.233 + 5.1) * 12543.1234) % 1
            readonly property real base: 0.25 + (index % 5) * 0.14
            x: r1 * root.width
            y: r2 * root.height * 0.7
            width: index % 7 === 0 ? 2.5 : 1.5
            height: width
            radius: width / 2
            color: "#FFFFFF"
            opacity: base
            SequentialAnimation on opacity {
                running: root.animated && index % 7 === 0
                loops: Animation.Infinite
                NumberAnimation { to: 0.08; duration: 1300 + (index * 37) % 1500; easing.type: Easing.InOutSine }
                NumberAnimation { to: base; duration: 1300 + (index * 53) % 1500; easing.type: Easing.InOutSine }
            }
        }
    }

    // Ribbons of aurora that sway and breathe.
    Repeater {
        model: 4
        delegate: Rectangle {
            id: band
            required property int index
            readonly property color tint: index % 2 === 0 ? "#4DFFC3" : "#7B8CFF"
            property real sway: 0
            width: root.width * 0.34
            height: root.height * 0.75
            x: root.width * (0.05 + index * 0.26) + sway
            y: root.height * 0.02 + index * 8
            rotation: -6 + index * 4
            opacity: 0.8
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.alpha(band.tint, 0) }
                GradientStop { position: 0.35; color: Qt.alpha(band.tint, 0.3) }
                GradientStop { position: 0.7; color: Qt.alpha(band.tint, 0.1) }
                GradientStop { position: 1.0; color: Qt.alpha(band.tint, 0) }
            }
            SequentialAnimation on sway {
                running: root.animated
                loops: Animation.Infinite
                NumberAnimation { from: -40; to: 40; duration: 8000 + band.index * 1700; easing.type: Easing.InOutSine }
                NumberAnimation { from: 40; to: -40; duration: 8000 + band.index * 1700; easing.type: Easing.InOutSine }
            }
            SequentialAnimation on opacity {
                running: root.animated
                loops: Animation.Infinite
                NumberAnimation { from: 0.5; to: 0.95; duration: 3600 + band.index * 900; easing.type: Easing.InOutSine }
                NumberAnimation { from: 0.95; to: 0.5; duration: 3600 + band.index * 900; easing.type: Easing.InOutSine }
            }
        }
    }

    // Dark mountains along the bottom.
    Repeater {
        model: 7
        delegate: Rectangle {
            required property int index
            readonly property real h: root.height * (0.12 + ((index * 37) % 17) / 100)
            readonly property real s: h * 1.4142
            readonly property real cx: root.width * (index / 6)
            width: s
            height: s
            rotation: 45
            x: cx - s / 2
            y: root.height - h + h - s / 2
            color: "#050D14"
        }
    }
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: root.height * 0.08
        color: "#050D14"
    }

}
