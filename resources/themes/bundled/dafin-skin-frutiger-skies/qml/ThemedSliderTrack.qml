import QtQuick
import Drift

// Frutiger Aero Skies: slider track. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property real position: control ? Math.max(0, Math.min(1, control.visualPosition)) : 0
    readonly property bool dragging: !!(control && control.pressed === true)

    radius: height / 2
    color: "#CFE6F5"
    border.width: 1
    border.color: "#8CC3E4"

    Rectangle {
        width: Math.max(root.height, root.position * root.width)
        height: parent.height
        radius: parent.radius
        visible: root.position > 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#59C8FA" }
            GradientStop { position: 1.0; color: "#168AD8" }
        }
        // Follows programmatic changes smoothly, but never trails a drag.
        Behavior on width {
            enabled: !root.dragging && !EditorState.previewDragActive
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easingInOut }
        }
    }
}
