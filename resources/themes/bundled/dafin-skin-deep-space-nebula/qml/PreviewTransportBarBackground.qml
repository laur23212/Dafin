import QtQuick
import Drift

// Deep Space Nebula: preview transport bar. Visual only.
Rectangle {
    id: root
    property var control

    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.lighter(Theme.panelBackground, 1.12) }
        GradientStop { position: 1.0; color: Qt.darker(Theme.panelBackground, 1.15) }
    }
}
