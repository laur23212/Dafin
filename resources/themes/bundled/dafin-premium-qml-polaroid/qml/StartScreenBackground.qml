import QtQuick
import Drift

// Polaroid (Dafin Premium QML theme): the start screen, cream paper, instant photos and the rainbow stripe. Motion stops with Reduce motion on. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#FAF5EC" }
        GradientStop { position: 1.0; color: Theme.appBackground }
    }

    // The rainbow stripe across the page.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        y: root.height * 0.82
        height: 10
        opacity: 0.7
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#E2493B" }
            GradientStop { position: 0.199; color: "#E2493B" }
            GradientStop { position: 0.2; color: "#F08A2C" }
            GradientStop { position: 0.399; color: "#F08A2C" }
            GradientStop { position: 0.4; color: "#F4C430" }
            GradientStop { position: 0.599; color: "#F4C430" }
            GradientStop { position: 0.6; color: "#5BAA4A" }
            GradientStop { position: 0.799; color: "#5BAA4A" }
            GradientStop { position: 0.8; color: "#2F7FC1" }
            GradientStop { position: 1.0; color: "#2F7FC1" }
        }
    }

    // Instant photos that drop in, tilt and develop from dark to colour.
    Repeater {
        model: 7
        delegate: Item {
            id: photo
            required property int index
            readonly property real r1: Math.abs(Math.sin(index * 12.9898 + 9.2) * 43758.5453) % 1
            readonly property real r2: Math.abs(Math.sin(index * 78.233 + 9.2) * 12543.1234) % 1
            readonly property real tilt: -12 + photo.r2 * 24
            readonly property color picture: photo.index % 5 === 0 ? "#E9A06A" : (photo.index % 5 === 1 ? "#7FB2D9"
                                            : (photo.index % 5 === 2 ? "#9CC98A" : (photo.index % 5 === 3 ? "#E7C46A" : "#D98AA6")))
            property real develop: 0
            property real drop: 0
            width: Math.min(150, root.width * 0.15)
            height: width * 1.18
            x: root.width * (0.06 + photo.index * 0.13) + photo.r1 * 20
            y: root.height * (0.22 + (photo.index % 2) * 0.22) - 40 * (1 - photo.drop)
            rotation: photo.tilt * photo.drop
            opacity: photo.drop
            // Shadow.
            Rectangle {
                x: 3
                y: 5
                width: parent.width
                height: parent.height
                radius: 3
                color: "#1F3A2A10"
            }
            Rectangle {
                anchors.fill: parent
                radius: 3
                color: "#FFFFFF"
                border.width: 1
                border.color: "#E7DFD2"
            }
            // The picture, dark until it develops.
            Rectangle {
                x: parent.width * 0.07
                y: parent.width * 0.07
                width: parent.width * 0.86
                height: width
                color: Qt.rgba(0.17 + (photo.picture.r - 0.17) * photo.develop,
                               0.16 + (photo.picture.g - 0.16) * photo.develop,
                               0.15 + (photo.picture.b - 0.15) * photo.develop, 1)
                Rectangle {
                    width: parent.width * 0.3
                    height: width
                    radius: width / 2
                    x: parent.width * 0.58
                    y: parent.height * 0.14
                    color: "#FFF4D6"
                    opacity: 0.8 * photo.develop
                }
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: parent.height * 0.35
                    color: Qt.darker(photo.picture, 1.35)
                    opacity: photo.develop
                }
            }
            SequentialAnimation {
                running: root.animated
                loops: Animation.Infinite
                PauseAnimation { duration: photo.index * 900 }
                NumberAnimation { target: photo; property: "drop"; from: 0; to: 1; duration: 700; easing.type: Easing.OutBack }
                NumberAnimation { target: photo; property: "develop"; from: 0; to: 1; duration: 3200; easing.type: Easing.InOutQuad }
                PauseAnimation { duration: 9000 }
                ParallelAnimation {
                    NumberAnimation { target: photo; property: "drop"; to: 0; duration: 600; easing.type: Easing.InQuad }
                    NumberAnimation { target: photo; property: "develop"; to: 0; duration: 600 }
                }
                PauseAnimation { duration: (6 - photo.index) * 900 + 600 }
            }
        }
    }
}
