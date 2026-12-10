import QtQuick
import Drift

// Dafin Premium: a panel is a rounded card with the navy gradient of the update window and a
// thin blue-grey border. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    radius: control && control.radius !== undefined ? control.radius : Theme.radiusMd
    border.width: control && control.border ? control.border.width : 1
    border.color: control && control.border ? control.border.color : Theme.panelBorder
    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.lighter(Theme.panelBackground, 1.08) }
        GradientStop { position: 1.0; color: Qt.darker(Theme.panelBackground, 1.1) }
    }
}
