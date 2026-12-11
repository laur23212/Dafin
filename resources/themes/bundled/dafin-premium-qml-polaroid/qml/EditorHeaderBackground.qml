import QtQuick
import Drift

// Polaroid (Dafin Premium QML theme): the header under the title bar. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"
    gradient: Gradient {
        GradientStop { position: 0.0; color: root.lightLook ? Theme.panelBackground : Qt.lighter(Theme.panelBackground, 1.0) }
        GradientStop { position: 1.0; color: root.lightLook ? Qt.darker(Theme.panelBackground, 1.025) : Qt.darker(Theme.panelBackground, 1.18) }
    }

    // The rainbow stripe.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 3
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#E2493B" }
            GradientStop { position: 0.199; color: "#E2493B" }
            GradientStop { position: 0.2; color: "#F08A2C" }
            GradientStop { position: 0.399; color: "#F08A2C" }
            GradientStop { position: 0.4; color: "#F4C430" }
            GradientStop { position: 0.599; color: "#F4C430" }
            GradientStop { position: 0.6; color: "#5BAA4A" }
            GradientStop { position: 0.799; color: "#5BAA4A" }
            GradientStop { position: 0.8; color: "#2F7FC1" }
            GradientStop { position: 1.0; color: "#2F7FC1" }
        }
    }
}
