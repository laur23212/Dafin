import QtQuick
import Drift

// Handheld DMG: timeline toolbar. Visual only.
Rectangle {
    id: root
    property var control

    gradient: Gradient {
        GradientStop { position: 0.0; color: Theme.panelBackground }
        GradientStop { position: 1.0; color: Theme.panelBackground }
    }
}
