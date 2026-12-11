import QtQuick
import Drift

// Super 8 (Dafin Premium QML theme): the start screen, film strips, projector flicker and turning reels. Motion stops with Reduce motion on. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    color: "#0E0E10"

    // The projector's light: a warm cone from the top that flickers a little.
    Rectangle {
        id: beam
        width: root.width * 0.9
        height: root.height * 1.1
        x: (root.width - width) / 2
        y: -root.height * 0.05
        radius: width / 2
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#26F2D9A8" }
            GradientStop { position: 0.7; color: "#08F2D9A8" }
            GradientStop { position: 1.0; color: "#00F2D9A8" }
        }
        SequentialAnimation on opacity {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { to: 0.82; duration: 90 }
            NumberAnimation { to: 1.0; duration: 140 }
            PauseAnimation { duration: 900 }
            NumberAnimation { to: 0.9; duration: 70 }
            NumberAnimation { to: 1.0; duration: 120 }
            PauseAnimation { duration: 1600 }
        }
    }

    // Dust in the beam.
    Repeater {
        model: 40
        delegate: Rectangle {
            id: speck
            required property int index
            readonly property real r1: Math.abs(Math.sin(index * 12.9898 + 5.3) * 43758.5453) % 1
            readonly property real r2: Math.abs(Math.sin(index * 78.233 + 5.3) * 12543.1234) % 1
            width: 1.5 + speck.r2 * 1.5
            height: width
            radius: width / 2
            color: "#F3EBDD"
            x: speck.r1 * root.width
            y: speck.r2 * root.height
            opacity: 0
            SequentialAnimation on opacity {
                running: root.animated
                loops: Animation.Infinite
                PauseAnimation { duration: speck.r1 * 3000 }
                NumberAnimation { to: 0.55; duration: 400 }
                NumberAnimation { to: 0; duration: 900 }
                PauseAnimation { duration: 1500 + speck.r2 * 2500 }
            }
        }
    }

    // Two film strips that roll the opposite ways along the top and bottom.
    Repeater {
        model: 2
        delegate: Item {
            id: strip
            required property int index
            readonly property real frame: 92
            width: root.width + strip.frame * 2
            height: 70
            y: strip.index === 0 ? root.height * 0.08 : root.height * 0.92 - height
            property real roll: 0
            x: strip.index === 0 ? -strip.frame + strip.roll : -strip.roll
            Rectangle {
                anchors.fill: parent
                color: "#16120C"
            }
            Repeater {
                model: Math.ceil(strip.width / strip.frame) + 1
                delegate: Item {
                    id: cell
                    required property int index
                    x: cell.index * strip.frame
                    width: strip.frame
                    height: strip.height
                    // The picture in each frame: an amber-to-rose wash.
                    Rectangle {
                        x: 8
                        y: 14
                        width: parent.width - 16
                        height: parent.height - 28
                        radius: 3
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: cell.index % 2 === 0 ? "#3A2A14" : "#2E1E1A" }
                            GradientStop { position: 1.0; color: cell.index % 2 === 0 ? "#21180D" : "#1C1310" }
                        }
                    }
                    // Sprocket holes, top and bottom.
                    Repeater {
                        model: 4
                        delegate: Rectangle {
                            required property int index
                            x: 6 + index * 22
                            y: 3
                            width: 10
                            height: 7
                            radius: 2
                            color: "#0E0E10"
                        }
                    }
                    Repeater {
                        model: 4
                        delegate: Rectangle {
                            required property int index
                            x: 6 + index * 22
                            y: cell.height - 10
                            width: 10
                            height: 7
                            radius: 2
                            color: "#0E0E10"
                        }
                    }
                }
            }
            NumberAnimation on roll {
                running: root.animated
                loops: Animation.Infinite
                from: 0
                to: strip.frame
                duration: 2400
            }
            opacity: 0.85
        }
    }

    // Vignette.
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#99000000" }
            GradientStop { position: 0.25; color: "#00000000" }
            GradientStop { position: 0.75; color: "#00000000" }
            GradientStop { position: 1.0; color: "#99000000" }
        }
    }
}
