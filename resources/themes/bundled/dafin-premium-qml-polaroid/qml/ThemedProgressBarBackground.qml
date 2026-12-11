import QtQuick
import Drift

// Polaroid (Dafin Premium QML theme): the progress bar. Visual only: no input, network or files.
// With Reduce motion on (animation durations 0) the motion stands still and the fill does not ease.
Rectangle {
    id: root
    property var control

    readonly property real fraction: control ? Math.max(0, Math.min(1, Number(control.value || 0))) : 0
    readonly property bool indeterminate: !!(control && control.indeterminate === true)
    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property int ease: control && control.easeDuration !== undefined ? control.easeDuration : 250

    radius: 2
    color: "#EAE3D6"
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
                GradientStop { position: 0.5; color: "#59FFFFFF" }
                GradientStop { position: 1.0; color: "#00FFFFFF" }
            }
            SequentialAnimation on x {
                running: root.animated && fill.visible && fill.width > 2
                loops: Animation.Infinite
                NumberAnimation { from: -shine.width; to: fill.width; duration: 2000; easing.type: Easing.InOutSine }
                PauseAnimation { duration: 600 }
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
        SequentialAnimation on x {
            running: root.animated && root.indeterminate
            loops: Animation.Infinite
            NumberAnimation { from: -sweep.width; to: root.width; duration: 1100; easing.type: Easing.InOutSine }
        }
    }
}
