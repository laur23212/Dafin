import QtQuick
import Drift

// Pastel Dream (Dafin Premium QML theme): the progress bar. Visual only: no input, network or files.
// With Reduce motion on (animation durations 0) the motion stands still and the fill does not ease.
Rectangle {
    id: root
    property var control

    readonly property real fraction: control ? Math.max(0, Math.min(1, Number(control.value || 0))) : 0
    readonly property bool indeterminate: !!(control && control.indeterminate === true)
    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property int ease: control && control.easeDuration !== undefined ? control.easeDuration : 250

    radius: height / 2
    color: "#E6E1F7"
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
            GradientStop { position: 0.0; color: "#A792FF" }
            GradientStop { position: 0.35; color: "#8FC8FF" }
            GradientStop { position: 0.7; color: "#7FE0CF" }
            GradientStop { position: 1.0; color: "#FFC07A" }
        }

        Behavior on width {
            enabled: root.animated
            NumberAnimation { duration: root.ease; easing.type: Easing.OutCubic }
        }

        // Tiny bubbles drifting along the fill.
        Repeater {
            model: 6
            delegate: Rectangle {
                id: dot
                required property int index
                property real run: 0
                width: Math.max(3, root.height * 0.55)
                height: width
                radius: width / 2
                y: (root.height - height) / 2
                x: -width + dot.run
                color: "#99FFFFFF"
                SequentialAnimation on run {
                    running: root.animated && fill.visible && fill.width > 2
                    loops: Animation.Infinite
                    PauseAnimation { duration: dot.index * 420 }
                    NumberAnimation { from: 0; to: fill.width + dot.width; duration: 2500; easing.type: Easing.InOutSine }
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
            GradientStop { position: 0.0; color: "#A792FF" }
            GradientStop { position: 0.35; color: "#8FC8FF" }
            GradientStop { position: 0.7; color: "#7FE0CF" }
            GradientStop { position: 1.0; color: "#FFC07A" }
        }
        SequentialAnimation on x {
            running: root.animated && root.indeterminate
            loops: Animation.Infinite
            NumberAnimation { from: -sweep.width; to: root.width; duration: 1300; easing.type: Easing.InOutSine }
        }
    }
}
