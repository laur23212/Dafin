import QtQuick
import Drift

// Royal Velvet (Dafin Premium QML theme): the start screen, deep velvet, gold hairlines, an art deco sunburst and drifting gold dust. Motion stops with Reduce motion on. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#1A1230" }
        GradientStop { position: 1.0; color: "#08060F" }
    }

    // The sunburst: fine gold rays from below the centre, slowly breathing.
    Item {
        id: burst
        width: Math.max(root.width, root.height) * 1.4
        height: width
        x: (root.width - width) / 2
        y: root.height * 0.95 - height / 2
        Repeater {
            model: 48
            delegate: Rectangle {
                required property int index
                width: 1
                height: burst.height / 2
                x: burst.width / 2
                y: 0
                transform: Rotation { origin.x: 0; origin.y: burst.height / 2; angle: index * 7.5 }
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#00E8C77A" }
                    GradientStop { position: 1.0; color: index % 2 === 0 ? "#40E8C77A" : "#1AE8C77A" }
                }
            }
        }
        SequentialAnimation on opacity {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { from: 0.6; to: 1.0; duration: 5000; easing.type: Easing.InOutSine }
            NumberAnimation { from: 1.0; to: 0.6; duration: 5000; easing.type: Easing.InOutSine }
        }
        SequentialAnimation on rotation {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { from: -4; to: 4; duration: 24000; easing.type: Easing.InOutSine }
            NumberAnimation { from: 4; to: -4; duration: 24000; easing.type: Easing.InOutSine }
        }
    }

    // Gold dust rising and twinkling.
    Repeater {
        model: 44
        delegate: Rectangle {
            id: dust
            required property int index
            readonly property real r1: Math.abs(Math.sin(index * 12.9898 + 4.4) * 43758.5453) % 1
            readonly property real r2: Math.abs(Math.sin(index * 78.233 + 4.4) * 12543.1234) % 1
            readonly property real r3: Math.abs(Math.sin(index * 39.425 + 4.4) * 24634.6345) % 1
            property real rise: 0
            width: 1.5 + dust.r3 * 2.5
            height: width
            radius: width / 2
            color: dust.index % 3 === 0 ? "#FFF2C9" : "#E8C77A"
            x: dust.r1 * root.width + Math.sin(dust.rise * 6 + dust.index) * 10
            y: root.height - dust.rise * root.height * (0.6 + dust.r2 * 0.5)
            opacity: (1 - dust.rise) * 0.9
            SequentialAnimation on rise {
                running: root.animated
                loops: Animation.Infinite
                PauseAnimation { duration: dust.r2 * 8000 }
                NumberAnimation { from: 0; to: 1; duration: 9000 + dust.r3 * 6000; easing.type: Easing.OutSine }
            }
        }
    }

    // A double gold frame, the deco touch.
    Rectangle {
        anchors.fill: parent
        anchors.margins: 18
        color: "transparent"
        border.width: 1
        border.color: "#55E8C77A"
        radius: 4
    }
    Rectangle {
        anchors.fill: parent
        anchors.margins: 24
        color: "transparent"
        border.width: 1
        border.color: "#26E8C77A"
        radius: 2
    }
}
