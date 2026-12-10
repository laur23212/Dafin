import QtQuick
import Drift

// Glass Aurora: the header bar under the title bar. Visual only.
Rectangle {
    id: root
    property var control

    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.alpha(Theme.raisedBackground, 0.9) }
        GradientStop { position: 1.0; color: Qt.alpha(Theme.panelBackground, 0.9) }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: "#1FFFFFFF"
    }
}
