import QtQuick
import Drift

// Dafin Premium: the header bar under the title bar. A quiet navy gradient with a one-pixel
// hairline along its foot. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    gradient: Gradient {
        GradientStop { position: 0.0; color: "#121828" }
        GradientStop { position: 1.0; color: "#0D1220" }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: "#232C42"
    }
}
