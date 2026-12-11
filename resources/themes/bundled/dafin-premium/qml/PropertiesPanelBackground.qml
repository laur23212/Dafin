import QtQuick
import Drift

// Dafin Premium: the properties panel surface, the same navy gradient as the other panels
// (clear on a phone, where the panel is a sheet). Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool sheet: !!(control && control.sheetMode === true)
    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"

    color: "transparent"
    gradient: root.sheet ? null : panelGradient

    Gradient {
        id: panelGradient
        GradientStop { position: 0.0; color: root.lightLook ? Theme.panelBackground : Qt.lighter(Theme.panelBackground, 1.08) }
        GradientStop { position: 1.0; color: root.lightLook ? Qt.darker(Theme.panelBackground, 1.02) : Qt.darker(Theme.panelBackground, 1.1) }
    }
}
