import QtQuick
import Drift

// Chroma RGB (Dafin Premium QML theme): the progress bar. Motion stops with Reduce motion on. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property real fraction: control ? Math.max(0, Math.min(1, Number(control.value || 0))) : 0
    readonly property bool indeterminate: !!(control && control.indeterminate === true)
    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property int ease: control && control.easeDuration !== undefined ? control.easeDuration : 250
    property real hue: 0

    radius: height / 2
    color: "#15181E"
    clip: true

    NumberAnimation on hue {
        running: root.animated
        loops: Animation.Infinite
        from: 0
        to: 1
        duration: 3000
    }

    // The fill cycles through the rainbow.
    Rectangle {
        id: fill
        visible: !root.indeterminate
        width: root.width * root.fraction
        height: parent.height
        radius: root.radius
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Qt.hsla(root.hue, 0.9, 0.55, 1) }
            GradientStop { position: 0.5; color: Qt.hsla((root.hue + 0.18) % 1, 0.9, 0.55, 1) }
            GradientStop { position: 1.0; color: Qt.hsla((root.hue + 0.36) % 1, 0.9, 0.55, 1) }
        }
        Behavior on width {
            enabled: root.animated
            NumberAnimation { duration: root.ease; easing.type: Easing.OutCubic }
        }
    }

    Rectangle {
        id: sweep
        visible: root.indeterminate
        width: Math.max(root.height * 4, root.width * 0.3)
        height: parent.height
        radius: root.radius
        x: -width
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Qt.hsla(root.hue, 0.9, 0.55, 1) }
            GradientStop { position: 1.0; color: Qt.hsla((root.hue + 0.3) % 1, 0.9, 0.55, 1) }
        }
        SequentialAnimation on x {
            running: root.animated && root.indeterminate
            loops: Animation.Infinite
            NumberAnimation { from: -sweep.width; to: root.width; duration: 1000; easing.type: Easing.InOutSine }
        }
    }
}
