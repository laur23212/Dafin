import QtQuick
import Drift

// Neon Drive (Dafin Premium QML theme): the slider handle. Visual only: no input, network or files.
Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))

    // A neon ring with a hot glow.
    Rectangle {
        anchors.centerIn: parent
        width: parent.width + (root.pressed ? 14 : 8)
        height: width
        radius: width / 2
        color: "#FF3DAE"
        opacity: root.pressed ? 0.35 : (root.hovered ? 0.25 : 0.12)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
        Behavior on width {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "#12091F"
        border.width: 2
        border.color: root.pressed ? "#26E0FF" : "#FF3DAE"
        Behavior on border.color {
            ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
    Rectangle {
        anchors.centerIn: parent
        width: parent.width * 0.3
        height: width
        radius: width / 2
        color: "#FFFFFF"
    }
}
