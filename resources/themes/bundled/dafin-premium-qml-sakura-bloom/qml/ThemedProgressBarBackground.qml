import QtQuick
import Drift

// Sakura Bloom (Dafin Premium QML theme): the progress bar. Visual only: no input, network or files.
// With Reduce motion on (animation durations 0) the motion stands still and the fill does not ease.
Rectangle {
    id: root
    property var control

    readonly property real fraction: control ? Math.max(0, Math.min(1, Number(control.value || 0))) : 0
    readonly property bool indeterminate: !!(control && control.indeterminate === true)
    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property int ease: control && control.easeDuration !== undefined ? control.easeDuration : 250

    radius: height / 2
    color: "#F6D9E5"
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
            GradientStop { position: 0.0; color: Theme.primary }
            GradientStop { position: 1.0; color: Theme.exportGlow }
        }

        Behavior on width {
            enabled: root.animated
            NumberAnimation { duration: root.ease; easing.type: Easing.OutCubic }
        }

        // Candy stripes that march along the fill.
        Item {
            id: stripes
            width: root.width + 24
            height: parent.height
            x: 0
            Repeater {
                model: Math.ceil(stripes.width / 12) + 1
                delegate: Rectangle {
                    required property int index
                    x: index * 12
                    y: -stripes.height
                    width: 5
                    height: stripes.height * 3
                    rotation: 30
                    color: "#55FFFFFF"
                }
            }
            NumberAnimation on x {
                running: root.animated && fill.visible && fill.width > 2
                loops: Animation.Infinite
                from: -12
                to: 0
                duration: 600
            }
        }
    }

    // A little glowing bead at the end of the fill, beating like a heart.
    Rectangle {
        visible: !root.indeterminate && fill.width > root.height
        width: root.height + 4
        height: width
        radius: width / 2
        x: fill.width - width + 2
        y: (root.height - height) / 2
        color: "#FFFFFF"
        border.width: 2
        border.color: Theme.primary
        SequentialAnimation on scale {
            running: root.animated && !root.indeterminate
            loops: Animation.Infinite
            NumberAnimation { from: 1.0; to: 1.25; duration: 180; easing.type: Easing.OutQuad }
            NumberAnimation { from: 1.25; to: 1.0; duration: 260; easing.type: Easing.InQuad }
            NumberAnimation { from: 1.0; to: 1.15; duration: 160; easing.type: Easing.OutQuad }
            NumberAnimation { from: 1.15; to: 1.0; duration: 240; easing.type: Easing.InQuad }
            PauseAnimation { duration: 700 }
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
