import QtQuick
import Drift

// Ocean Breeze (Dafin Premium QML theme): the start screen, rolling waves, sea glass and a pearl handle. Motion stops with Reduce motion on. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#F4FBFF" }
        GradientStop { position: 0.6; color: "#E6F5FB" }
        GradientStop { position: 1.0; color: "#D3EEF5" }
    }

    // The sun's glint on the water.
    Rectangle {
        width: Math.min(root.width, root.height) * 0.5
        height: width
        radius: width / 2
        x: root.width * 0.72 - width / 2
        y: root.height * 0.12
        color: "#FFF5D6"
        opacity: 0.6
    }

    // Layers of waves, each a row of wide crests sliding along at its own pace.
    Repeater {
        model: 4
        delegate: Item {
            id: layer
            required property int index
            readonly property real crest: 220 + layer.index * 40
            readonly property color tone: layer.index === 0 ? "#BFE6F3" : (layer.index === 1 ? "#93D3EA"
                                         : (layer.index === 2 ? "#5CB9DA" : "#2A9CC8"))
            property real slide: 0
            width: root.width + layer.crest * 2
            height: root.height * (0.42 - layer.index * 0.07)
            x: (layer.index % 2 === 0 ? -layer.slide : layer.slide - layer.crest)
            y: root.height - height + Math.sin(layer.slide / layer.crest * 6.283) * 4
            Repeater {
                model: Math.ceil(layer.width / layer.crest) + 1
                delegate: Rectangle {
                    required property int index
                    x: index * layer.crest - layer.crest * 0.1
                    y: 0
                    width: layer.crest * 1.2
                    height: layer.height * 0.5
                    radius: height / 2
                    color: layer.tone
                }
            }
            Rectangle {
                y: layer.height * 0.25
                width: layer.width
                height: layer.height * 0.75
                color: layer.tone
            }
            NumberAnimation on slide {
                running: root.animated
                loops: Animation.Infinite
                from: 0
                to: layer.crest
                duration: 7000 - layer.index * 1200
            }
        }
    }

    // Gulls, two small arcs gliding by.
    Item {
        id: gull
        property real glide: 0
        x: -40 + gull.glide * (root.width + 80)
        y: root.height * 0.2 + Math.sin(gull.glide * 9) * 10
        width: 22
        height: 8
        Rectangle { x: 0; y: 2; width: 11; height: 2; radius: 1; rotation: 20; color: "#4A6E80" }
        Rectangle { x: 10; y: 2; width: 11; height: 2; radius: 1; rotation: -20; color: "#4A6E80" }
        SequentialAnimation on glide {
            running: root.animated
            loops: Animation.Infinite
            NumberAnimation { from: 0; to: 1; duration: 20000; easing.type: Easing.Linear }
            PauseAnimation { duration: 6000 }
        }
    }
}
