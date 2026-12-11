import QtQuick
import Drift

// Royal Velvet (Dafin Premium QML theme): the progress bar. Visual only: no input, network or files.
// With Reduce motion on (animation durations 0) the motion stands still and the fill does not ease.
Rectangle {
    id: root
    property var control

    readonly property real fraction: control ? Math.max(0, Math.min(1, Number(control.value || 0))) : 0
    readonly property bool indeterminate: !!(control && control.indeterminate === true)
    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property int ease: control && control.easeDuration !== undefined ? control.easeDuration : 250

    radius: height / 2
    color: "#231A38"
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
            GradientStop { position: 0.0; color: "#B8913E" }
            GradientStop { position: 0.5; color: "#F3DB9A" }
            GradientStop { position: 1.0; color: "#C9A24D" }
        }

        Behavior on width {
            enabled: root.animated
            NumberAnimation { duration: root.ease; easing.type: Easing.OutCubic }
        }

        // A soft light that sweeps across the fill.
        Rectangle {
            id: shine
            width: Math.max(root.height * 4, fill.width * 0.45)
            height: parent.height
            x: -width
            visible: fill.width > 2
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "#00FFFFFF" }
                GradientStop { position: 0.5; color: "#99FFF6D8" }
                GradientStop { position: 1.0; color: "#00FFFFFF" }
            }
            SequentialAnimation on x {
                running: root.animated && fill.visible && fill.width > 2
                loops: Animation.Infinite
                NumberAnimation { from: -shine.width; to: fill.width; duration: 1800; easing.type: Easing.InOutSine }
                PauseAnimation { duration: 300 }
            }
        }
        // Sparkles that wink on and off inside the gold.
        Repeater {
            model: 5
            delegate: Item {
                id: spark
                required property int index
                width: 6
                height: 6
                x: fill.width * ((spark.index * 0.21 + 0.08) % 1) - 3
                y: (root.height - height) / 2
                opacity: 0
                Rectangle { anchors.centerIn: parent; width: 6; height: 1.2; color: "#FFFFFF" }
                Rectangle { anchors.centerIn: parent; width: 1.2; height: 6; color: "#FFFFFF" }
                SequentialAnimation on opacity {
                    running: root.animated && fill.visible && fill.width > 12
                    loops: Animation.Infinite
                    PauseAnimation { duration: spark.index * 380 }
                    NumberAnimation { to: 1; duration: 220 }
                    NumberAnimation { to: 0; duration: 420 }
                    PauseAnimation { duration: 1400 }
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
            GradientStop { position: 0.0; color: "#B8913E" }
            GradientStop { position: 0.5; color: "#F3DB9A" }
            GradientStop { position: 1.0; color: "#C9A24D" }
        }
        SequentialAnimation on x {
            running: root.animated && root.indeterminate
            loops: Animation.Infinite
            NumberAnimation { from: -sweep.width; to: root.width; duration: 1100; easing.type: Easing.InOutSine }
        }
    }
}
