import QtQuick
import Drift

// Glass Aurora: preview transport bar. Visual only.
Rectangle {
    id: root
    property var control

    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.alpha(Theme.raisedBackground, 0.92) }
        GradientStop { position: 1.0; color: Qt.alpha(Theme.panelBackground, 0.92) }
    }
}
