import QtQuick
import Drift

// Kodachrome 1974: slider track. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property real position: control ? Math.max(0, Math.min(1, control.visualPosition)) : 0
    readonly property bool dragging: !!(control && control.pressed === true)

    radius: height / 2
    color: "#D8C49A"
    border.width: 1
    border.color: Theme.panelBorder

    Rectangle {
        width: Math.max(root.height, root.position * root.width)
        height: parent.height
        radius: parent.radius
        visible: root.position > 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#E9A91E" }
            GradientStop { position: 1.0; color: "#D9482E" }
        }
        // Follows programmatic changes smoothly, but never trails a drag.
        Behavior on width {
            enabled: !root.dragging && !EditorState.previewDragActive
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easingInOut }
        }
    }
}
