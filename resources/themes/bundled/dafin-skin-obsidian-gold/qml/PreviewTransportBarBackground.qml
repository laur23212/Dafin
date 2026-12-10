import QtQuick
import Drift

// Obsidian Gold: preview transport bar. Visual only.
Rectangle {
    id: root
    property var control

    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.lighter(Theme.panelBackground, 1.15) }
        GradientStop { position: 1.0; color: Theme.appBackground }
    }
}
