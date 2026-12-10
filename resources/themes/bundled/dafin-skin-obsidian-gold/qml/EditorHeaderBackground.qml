import QtQuick
import Drift

// Obsidian Gold: the header bar under the title bar. Visual only.
Rectangle {
    id: root
    property var control

    gradient: Gradient {
        GradientStop { position: 0.0; color: Theme.panelBackground }
        GradientStop { position: 1.0; color: Theme.appBackground }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: Qt.alpha(Theme.primary, 0.55)
    }
}
