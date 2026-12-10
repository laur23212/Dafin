import QtQuick
import Drift

// Matrix Rain: timeline toolbar. Visual only.
Rectangle {
    id: root
    property var control

    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.lighter(Theme.panelBackground, 1.1) }
        GradientStop { position: 1.0; color: Theme.panelBackground }
    }
}
