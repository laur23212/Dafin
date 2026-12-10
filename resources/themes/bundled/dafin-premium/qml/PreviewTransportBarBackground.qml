import QtQuick
import Drift

// Dafin Premium: the strip under the preview (play, step, fullscreen), a quiet gradient.
// Visual only.
Rectangle {
    id: root
    property var control

    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.lighter(Theme.panelBackground, 1.06) }
        GradientStop { position: 1.0; color: Theme.panelBackground }
    }
}
