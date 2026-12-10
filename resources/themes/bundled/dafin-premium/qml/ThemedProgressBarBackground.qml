import QtQuick
import Drift

// Dafin Premium: the progress bar of the update window. A rounded track, a green-to-blue fill and
// a soft shine that sweeps across the fill every 1.8 s. Visual only: no input, network or files.
// With Reduce motion on (animation durations 0) the shine stands still and the fill does not ease.
Rectangle {
    id: root
    property var control

    readonly property real fraction: control ? Math.max(0, Math.min(1, Number(control.value || 0))) : 0
    readonly property bool indeterminate: !!(control && control.indeterminate === true)
    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property int ease: control && control.easeDuration !== undefined ? control.easeDuration : 250

    radius: height / 2
    color: Theme.border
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
            GradientStop { position: 0.0; color: Theme.primary }
            GradientStop { position: 1.0; color: Theme.exportGlow }
        }

        Behavior on width {
            enabled: root.animated
            NumberAnimation { duration: root.ease; easing.type: Easing.OutCubic }
        }

        // The shine: a band of soft white, twice as wide as it is bright.
        Rectangle {
            id: shine
            width: Math.max(root.height * 4, fill.width * 0.5)
            height: parent.height
            x: -width
            visible: fill.width > 2
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "#00FFFFFF" }
                GradientStop { position: 0.5; color: "#66FFFFFF" }
                GradientStop { position: 1.0; color: "#00FFFFFF" }
            }
            SequentialAnimation on x {
                running: root.animated && fill.visible && fill.width > 2
                loops: Animation.Infinite
                NumberAnimation {
                    from: -shine.width
                    to: fill.width
                    duration: 1800
                    easing.type: Easing.InOutSine
                }
                PauseAnimation { duration: 250 }
            }
        }
    }

    // Unknown length: a short green-to-blue segment glides along the track.
    Rectangle {
        id: sweep
        visible: root.indeterminate
        width: Math.max(root.height * 4, root.width * 0.3)
        height: parent.height
        radius: root.radius
        x: -width
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Theme.primary }
            GradientStop { position: 1.0; color: Theme.exportGlow }
        }
        SequentialAnimation on x {
            running: root.animated && root.indeterminate
            loops: Animation.Infinite
            NumberAnimation { from: -sweep.width; to: root.width; duration: 1100; easing.type: Easing.InOutSine }
        }
    }
}
