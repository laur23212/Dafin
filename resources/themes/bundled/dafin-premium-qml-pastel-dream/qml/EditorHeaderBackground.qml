import QtQuick
import Drift

// Pastel Dream (Dafin Premium QML theme): the header under the title bar. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"
    gradient: Gradient {
        GradientStop { position: 0.0; color: root.lightLook ? Theme.panelBackground : Qt.lighter(Theme.panelBackground, 1.0) }
        GradientStop { position: 1.0; color: root.lightLook ? Qt.darker(Theme.panelBackground, 1.025) : Qt.darker(Theme.panelBackground, 1.18) }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 2
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#A792FF" }
            GradientStop { position: 0.35; color: "#8FC8FF" }
            GradientStop { position: 0.7; color: "#7FE0CF" }
            GradientStop { position: 1.0; color: "#FFC07A" }
        }
        opacity: 0.8
    }
}
