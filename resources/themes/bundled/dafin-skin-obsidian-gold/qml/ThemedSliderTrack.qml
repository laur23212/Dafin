import QtQuick
import Drift

// Obsidian Gold: slider track. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property real position: control ? Math.max(0, Math.min(1, control.visualPosition)) : 0
    readonly property bool dragging: !!(control && control.pressed === true)

    radius: 1
    color: "#25200F"
    border.width: 0
    border.color: "transparent"

    Rectangle {
        width: Math.max(root.height, root.position * root.width)
        height: parent.height
        radius: parent.radius
        visible: root.position > 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#B88A22" }
            GradientStop { position: 1.0; color: "#F0D27A" }
        }
        // Follows programmatic changes smoothly, but never trails a drag.
        Behavior on width {
            enabled: !root.dragging && !EditorState.previewDragActive
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easingInOut }
        }
    }
}
