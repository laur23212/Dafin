import QtQuick
import Drift

// Obsidian Gold: properties panel surface. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool sheet: !!(control && control.sheetMode === true)

    color: "transparent"
    gradient: root.sheet ? null : panelGradient

    Gradient {
        id: panelGradient
        GradientStop { position: 0.0; color: Qt.lighter(Theme.panelBackground, 1.15) }
        GradientStop { position: 1.0; color: Theme.appBackground }
    }
}
