import QtQuick
import Drift

// Lo-fi Nights (Dafin Premium QML theme): the progress bar. Visual only: no input, network or files.
// With Reduce motion on (animation durations 0) the motion stands still and the fill does not ease.
Rectangle {
    id: root
    property var control

    readonly property real fraction: control ? Math.max(0, Math.min(1, Number(control.value || 0))) : 0
    readonly property bool indeterminate: !!(control && control.indeterminate === true)
    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property int ease: control && control.easeDuration !== undefined ? control.easeDuration : 250

    radius: height / 2
    color: "#232848"
    clip: true

    Rectangle {
        id: fill
        visible: !root.indeterminate
        width: root.width * root.fraction
        height: parent.height
        radius: root.radius
        clip: true
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#FFB38A" }
            GradientStop { position: 1.0; color: "#B5A3FF" }
        }

        Behavior on width {
            enabled: root.animated
            NumberAnimation { duration: root.ease; easing.type: Easing.OutCubic }
        }

        // A little equaliser bouncing inside the fill.
        Row {
            anchors.verticalCenter: parent.verticalCenter
            x: 3
            spacing: 3
            Repeater {
                model: Math.max(0, Math.floor((root.width - 6) / 5))
                delegate: Rectangle {
                    id: bar
                    required property int index
                    property real level: 0.4
                    width: 2
                    height: Math.max(1, root.height * bar.level)
                    anchors.verticalCenter: parent.verticalCenter
                    radius: 1
                    color: "#55FFFFFF"
                    SequentialAnimation on level {
                        running: root.animated && fill.visible
                        loops: Animation.Infinite
                        NumberAnimation { to: 0.2 + ((bar.index * 37) % 7) / 10; duration: 260 + (bar.index * 53) % 240 }
                        NumberAnimation { to: 0.9; duration: 220 + (bar.index * 29) % 200 }
                        NumberAnimation { to: 0.35; duration: 300 + (bar.index * 41) % 260 }
                    }
                }
            }
        }
    }

    // Unknown length: a short segment glides along the track.
    Rectangle {
        id: sweep
        visible: root.indeterminate
        width: Math.max(root.height * 4, root.width * 0.3)
        height: parent.height
        radius: root.radius
        x: -width
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#FFB38A" }
            GradientStop { position: 1.0; color: "#B5A3FF" }
        }
        SequentialAnimation on x {
            running: root.animated && root.indeterminate
            loops: Animation.Infinite
            NumberAnimation { from: -sweep.width; to: root.width; duration: 1100; easing.type: Easing.InOutSine }
        }
    }
}
