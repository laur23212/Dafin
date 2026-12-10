import QtQuick
import Drift

// Kodachrome 1974: progress bar. Visual only: no input, network or files.
// With Reduce motion on (animation durations 0) the animation stands still.
Rectangle {
    id: root
    property var control

    readonly property real fraction: control ? Math.max(0, Math.min(1, Number(control.value || 0))) : 0
    readonly property bool indeterminate: !!(control && control.indeterminate === true)
    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property int ease: control && control.easeDuration !== undefined ? control.easeDuration : 250

    radius: 2
    color: "#2A1D10"
    border.width: 1
    border.color: "#1A1209"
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
            GradientStop { position: 0.0; color: "#F2B620" }
            GradientStop { position: 1.0; color: "#E9A91E" }
        }
        Behavior on width {
            enabled: root.animated
            NumberAnimation { duration: root.ease; easing.type: Easing.OutCubic }
        }

        Rectangle {
            id: shine
            width: Math.max(root.height * 4, fill.width * 0.5)
            height: parent.height
            x: -width
            visible: fill.width > 2
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "#00FFFFFF" }
                GradientStop { position: 0.5; color: "#66FFF4C8" }
                GradientStop { position: 1.0; color: "#00FFFFFF" }
            }
            SequentialAnimation on x {
                running: root.animated && fill.visible && fill.width > 2
                loops: Animation.Infinite
                NumberAnimation { from: -shine.width; to: fill.width; duration: 1800; easing.type: Easing.InOutSine }
                PauseAnimation { duration: 250 }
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
            GradientStop { position: 0.0; color: "#F2B620" }
            GradientStop { position: 1.0; color: "#E9A91E" }
        }
        SequentialAnimation on x {
            running: root.animated && root.indeterminate
            loops: Animation.Infinite
            NumberAnimation { from: -sweep.width; to: root.width; duration: 1100; easing.type: Easing.InOutSine }
        }
    }

    // Film sprocket holes along both edges.
    Repeater {
        model: Math.floor(root.width / 10)
        delegate: Rectangle {
            required property int index
            x: index * 10 + 3
            y: 1
            width: 5
            height: 2
            radius: 1
            color: "#E6D5B3"
            opacity: 0.55
        }
    }
    Repeater {
        model: Math.floor(root.width / 10)
        delegate: Rectangle {
            required property int index
            x: index * 10 + 3
            y: root.height - 3
            width: 5
            height: 2
            radius: 1
            color: "#E6D5B3"
            opacity: 0.55
        }
    }
}
