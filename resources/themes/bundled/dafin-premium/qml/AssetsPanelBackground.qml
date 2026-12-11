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
    // Light Premium themes keep the card almost flat: the dark gradient would turn white grey.
    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"
    gradient: Gradient {
        GradientStop { position: 0.0; color: root.lightLook ? Theme.panelBackground : Qt.lighter(Theme.panelBackground, 1.08) }
        GradientStop { position: 1.0; color: root.lightLook ? Qt.darker(Theme.panelBackground, 1.02) : Qt.darker(Theme.panelBackground, 1.1) }
    }
}
