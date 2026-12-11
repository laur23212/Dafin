import QtQuick
import Drift

// Chroma RGB (Dafin Premium QML theme): the header under the title bar. Visual only: no input, network or files.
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
            GradientStop { position: 0.0; color: "#FF3B5C" }
            GradientStop { position: 0.2; color: "#FFB020" }
            GradientStop { position: 0.4; color: "#00E5A0" }
            GradientStop { position: 0.6; color: "#00B3FF" }
            GradientStop { position: 0.8; color: "#7C4DFF" }
            GradientStop { position: 1.0; color: "#FF3BD4" }
        }
        opacity: 0.85
    }
}
