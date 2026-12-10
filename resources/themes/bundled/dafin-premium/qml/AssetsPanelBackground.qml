import QtQuick
import Drift

// Dafin Premium: the media / effects panel, a rounded card with the navy gradient.
// Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    radius: Theme.c.assetsPanel.radius
    border.width: Theme.c.assetsPanel.borderWidth
    border.color: Theme.panelBorder
    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.lighter(Theme.panelBackground, 1.08) }
        GradientStop { position: 1.0; color: Qt.darker(Theme.panelBackground, 1.1) }
    }
}
