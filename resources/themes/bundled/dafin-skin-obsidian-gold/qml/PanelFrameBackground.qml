import QtQuick
import Drift

// Obsidian Gold: panel surface. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    radius: control && control.radius !== undefined ? control.radius : Theme.radiusMd
    border.width: control && control.border ? control.border.width : 1
    border.color: control && control.border ? control.border.color : Theme.panelBorder
    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.lighter(Theme.panelBackground, 1.15) }
        GradientStop { position: 1.0; color: Theme.appBackground }
    }

    Item {
        anchors.fill: parent
        anchors.margins: 2
        clip: true
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            color: "transparent"
            border.width: 1
            border.color: Qt.alpha(Theme.primary, 0.16)
        }

    }
}
