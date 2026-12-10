import QtQuick
import Drift

// Frutiger Aero Skies: preview transport bar. Visual only.
Rectangle {
    id: root
    property var control

    gradient: Gradient {
        GradientStop { position: 0.0; color: "#FFFFFF" }
        GradientStop { position: 1.0; color: Theme.panelBackground }
    }
}
