import QtQuick
import Drift

// Handheld DMG: slider track. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property real position: control ? Math.max(0, Math.min(1, control.visualPosition)) : 0
    readonly property bool dragging: !!(control && control.pressed === true)

    radius: 0
    color: Theme.appBackground
    border.width: 2
    border.color: Theme.border

    Rectangle {
        width: Math.max(root.height, root.position * root.width)
        height: parent.height
        radius: parent.radius
        visible: root.position > 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Theme.primary }
            GradientStop { position: 1.0; color: Theme.primary }
        }
        // Follows programmatic changes smoothly, but never trails a drag.
        Behavior on width {
            enabled: !root.dragging && !EditorState.previewDragActive
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easingInOut }
        }
    }
}
