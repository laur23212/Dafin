import QtQuick
import Drift

// Glass Aurora: properties panel surface. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool sheet: !!(control && control.sheetMode === true)

    color: "transparent"
    gradient: root.sheet ? null : panelGradient

    Gradient {
        id: panelGradient
        GradientStop { position: 0.0; color: Qt.alpha(Theme.raisedBackground, 0.92) }
        GradientStop { position: 1.0; color: Qt.alpha(Theme.panelBackground, 0.92) }
    }
}
