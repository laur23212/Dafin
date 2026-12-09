import QtQuick
import Drift

// Dafin Premium: the properties panel surface, the same navy gradient as the other panels
// (clear on a phone, where the panel is a sheet). Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool sheet: !!(control && control.sheetMode === true)

    color: "transparent"
    gradient: root.sheet ? null : panelGradient

    Gradient {
        id: panelGradient
        GradientStop { position: 0.0; color: "#161D30" }
        GradientStop { position: 1.0; color: "#0F1524" }
    }
}
