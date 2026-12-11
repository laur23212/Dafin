import QtQuick
import Drift

// Neon Drive (Dafin Premium QML theme): the progress bar. Visual only: no input, network or files.
// With Reduce motion on (animation durations 0) the motion stands still and the fill does not ease.
Rectangle {
    id: root
    property var control

    readonly property real fraction: control ? Math.max(0, Math.min(1, Number(control.value || 0))) : 0
    readonly property bool indeterminate: !!(control && control.indeterminate === true)
    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property int ease: control && control.easeDuration !== undefined ? control.easeDuration : 250

    radius: height / 2
    color: "#1C1233"
    clip: false

    // The glow of the tube, pulsing gently under the fill.
    Rectangle {
        visible: !root.indeterminate && fill.width > 2
        x: -3
        y: -3
        width: fill.width + 6
        height: root.height + 6
        radius: height / 2
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#66FF3DAE" }
            GradientStop { position: 1.0; color: "#6626E0FF" }
        }
        SequentialAnimation on opacity {
            running: root.animated && !root.indeterminate
            loops: Animation.Infinite
            NumberAnimation { from: 0.35; to: 0.85; duration: 900; easing.type: Easing.InOutSine }
            NumberAnimation { from: 0.85; to: 0.35; duration: 900; easing.type: Easing.InOutSine }
        }
    }
    Rectangle {
        id: fill
        visible: !root.indeterminate
        width: root.width * root.fraction
        height: parent.height
        radius: root.radius
        clip: true
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#FF3DAE" }
            GradientStop { position: 1.0; color: "#26E0FF" }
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
                GradientStop { position: 0.5; color: "#88FFFFFF" }
                GradientStop { position: 1.0; color: "#00FFFFFF" }
            }
            SequentialAnimation on x {
                running: root.animated && fill.visible && fill.width > 2
                loops: Animation.Infinite
                NumberAnimation { from: -shine.width; to: fill.width; duration: 1400; easing.type: Easing.InOutSine }
                PauseAnimation { duration: 200 }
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
            GradientStop { position: 0.0; color: "#FF3DAE" }
            GradientStop { position: 1.0; color: "#26E0FF" }
        }
        SequentialAnimation on x {
            running: root.animated && root.indeterminate
            loops: Animation.Infinite
            NumberAnimation { from: -sweep.width; to: root.width; duration: 1100; easing.type: Easing.InOutSine }
        }
    }
}
