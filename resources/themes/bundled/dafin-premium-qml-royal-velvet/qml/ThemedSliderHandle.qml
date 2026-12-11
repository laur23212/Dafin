import QtQuick
import Drift

// Royal Velvet (Dafin Premium QML theme): the slider handle. Visual only: no input, network or files.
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
        color: "#E8C77A"
        opacity: root.pressed ? 0.28 : (root.hovered ? 0.15 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    // A cut gem: a turned square of gold with a lit facet.
    Rectangle {
        id: gem
        anchors.centerIn: parent
        width: parent.width * 0.74
        height: width
        rotation: root.pressed ? 135 : 45
        radius: 2
        border.width: 1
        border.color: "#FFF2C9"
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#F7E3A8" }
            GradientStop { position: 0.5; color: "#D9B45E" }
            GradientStop { position: 1.0; color: "#9C7A2E" }
        }
        Behavior on rotation {
            NumberAnimation { duration: Theme.durationBase; easing.type: Easing.OutBack }
        }
        Rectangle {
            width: gem.width * 0.4
            height: width
            x: gem.width * 0.14
            y: gem.height * 0.14
            color: "#66FFFFFF"
        }
    }
}
