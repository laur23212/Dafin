import QtQuick
import Drift

// Carbon Pro (Dafin Premium QML theme): the slider handle. Visual only: no input, network or files.
Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    // A machined fader cap with a groove that lights while it is held.
    Rectangle {
        anchors.centerIn: parent
        width: Math.round(parent.width * 0.62)
        height: parent.height
        radius: 2
        border.width: 1
        border.color: root.hovered || root.pressed ? Theme.primary : "#3A404B"
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#4A505C" }
            GradientStop { position: 0.5; color: "#2B3038" }
            GradientStop { position: 1.0; color: "#1E2228" }
        }
        Rectangle {
            anchors.centerIn: parent
            width: parent.width - 3
            height: 2
            color: root.pressed ? "#22D3EE" : (root.hovered ? Theme.primary : "#C8CDD6")
            Behavior on color {
                ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
            }
        }
    }
}
