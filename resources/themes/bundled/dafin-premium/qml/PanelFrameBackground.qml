import QtQuick
import Drift

// Dafin Premium: a panel is a rounded card with the navy gradient of the update window and a
// thin blue-grey border. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    radius: control && control.radius !== undefined ? control.radius : Theme.radiusMd
    border.width: control && control.border ? control.border.width : 1
    border.color: control && control.border ? control.border.color : "#2C3650"
    gradient: Gradient {
        GradientStop { position: 0.0; color: "#161D30" }
        GradientStop { position: 1.0; color: "#0F1524" }
    }
}
