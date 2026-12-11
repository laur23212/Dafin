import QtQuick
import Drift

// Pastel Dream (Dafin Premium QML theme): the slider handle. Visual only: no input, network or files.
Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    Rectangle {
        anchors.centerIn: parent
        width: parent.width + 10
        height: width
        radius: width / 2
        color: "#B9A8FF"
        opacity: root.pressed ? 0.3 : (root.hovered ? 0.18 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    // A pastel ring (lavender to mint) around a white centre.
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        rotation: root.pressed ? 180 : 0
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#A792FF" }
            GradientStop { position: 1.0; color: "#6ED9C8" }
        }
        Behavior on rotation {
            NumberAnimation { duration: Theme.durationSlow; easing.type: Easing.OutBack }
        }
    }
    Rectangle {
        anchors.centerIn: parent
        width: parent.width - 6
        height: width
        radius: width / 2
        color: "#FFFFFF"
    }
}
