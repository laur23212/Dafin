import QtQuick
import Drift

// Vaporwave Sunset: properties panel surface. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool sheet: !!(control && control.sheetMode === true)

    color: "transparent"
    gradient: root.sheet ? null : panelGradient

    Gradient {
        id: panelGradient
        GradientStop { position: 0.0; color: Theme.raisedBackground }
        GradientStop { position: 1.0; color: Theme.panelBackground }
    }
}
