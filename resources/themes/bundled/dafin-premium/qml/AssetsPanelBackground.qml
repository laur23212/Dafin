import QtQuick
import Drift

// Dafin Premium: the media / effects panel, a rounded card with the navy gradient.
// Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    radius: Theme.c.assetsPanel.radius
    border.width: Theme.c.assetsPanel.borderWidth
    border.color: "#2C3650"
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#161D30" }
        GradientStop { position: 1.0; color: "#0F1524" }
    }
}
