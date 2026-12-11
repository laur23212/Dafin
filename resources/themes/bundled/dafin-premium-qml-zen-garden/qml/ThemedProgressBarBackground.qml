import QtQuick
import Drift

// Zen Garden (Dafin Premium QML theme): the progress bar. Visual only: no input, network or files.
// With Reduce motion on (animation durations 0) the motion stands still and the fill does not ease.
Rectangle {
    id: root
    property var control

    readonly property real fraction: control ? Math.max(0, Math.min(1, Number(control.value || 0))) : 0
    readonly property bool indeterminate: !!(control && control.indeterminate === true)
    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property int ease: control && control.easeDuration !== undefined ? control.easeDuration : 250

    radius: height / 2
    color: "#E3E6DC"
    clip: false

    Rectangle {
        id: fill
        visible: !root.indeterminate
        width: root.width * root.fraction
        height: parent.height
        radius: root.radius
        clip: true
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#4F7F5B" }
            GradientStop { position: 1.0; color: "#94A97E" }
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
                GradientStop { position: 0.5; color: "#4DFFFFFF" }
                GradientStop { position: 1.0; color: "#00FFFFFF" }
            }
            SequentialAnimation on x {
                running: root.animated && fill.visible && fill.width > 2
                loops: Animation.Infinite
                NumberAnimation { from: -shine.width; to: fill.width; duration: 3200; easing.type: Easing.InOutSine }
                PauseAnimation { duration: 1500 }
            }
        }
    }

    // A ripple that opens from the end of the fill.
    Rectangle {
        id: endRipple
        visible: !root.indeterminate && fill.width > root.height
        property real grow: 0
        width: root.height + endRipple.grow * root.height * 2.2
        height: width
        radius: width / 2
        x: fill.width - width / 2
        y: (root.height - height) / 2
        color: "transparent"
        border.width: 1
        border.color: "#4F7F5B"
        opacity: 0.7 * (1 - endRipple.grow)
        NumberAnimation on grow {
            running: root.animated && endRipple.visible
            loops: Animation.Infinite
            from: 0
            to: 1
            duration: 2200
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
            GradientStop { position: 0.0; color: "#4F7F5B" }
            GradientStop { position: 1.0; color: "#94A97E" }
        }
        SequentialAnimation on x {
            running: root.animated && root.indeterminate
            loops: Animation.Infinite
            NumberAnimation { from: -sweep.width; to: root.width; duration: 1600; easing.type: Easing.InOutSine }
        }
    }
}
