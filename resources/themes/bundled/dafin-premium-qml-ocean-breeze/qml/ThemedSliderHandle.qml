import QtQuick
import Drift

// Ocean Breeze (Dafin Premium QML theme): the slider handle. Visual only: no input, network or files.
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
        color: "#1290D0"
        opacity: root.pressed ? 0.24 : (root.hovered ? 0.12 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    // A pearl: white to sea blue with a bright glint.
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        border.width: 1
        border.color: root.hovered || root.pressed ? "#1290D0" : "#9CC9DB"
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#FFFFFF" }
            GradientStop { position: 1.0; color: "#CFEAF5" }
        }
        Rectangle {
            width: parent.width * 0.32
            height: width
            radius: width / 2
            x: parent.width * 0.2
            y: parent.height * 0.16
            color: "#FFFFFF"
        }
    }
}
