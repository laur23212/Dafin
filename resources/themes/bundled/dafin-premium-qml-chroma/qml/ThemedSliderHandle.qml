import QtQuick
import Drift

// Chroma RGB (Dafin Premium QML theme): the slider handle. Visual only: no input, network or files.
Item {
    id: root
    property var control

    readonly property bool pressed: !!(control && control.pressed === true)
    readonly property bool hovered: !!(control && (control.hovered === true || control.visualFocus === true))
    readonly property bool cycling: Theme.durationFast > 0 && (root.pressed || root.hovered) && root.visible
    property real hue: 0.45

    // The ring cycles through the colours while the handle is touched.
    NumberAnimation on hue {
        running: root.cycling
        loops: Animation.Infinite
        from: 0
        to: 1
        duration: 1600
    }

    Rectangle {
        anchors.centerIn: parent
        width: parent.width + 10
        height: width
        radius: width / 2
        color: Qt.hsla(root.hue, 0.9, 0.55, 1)
        opacity: root.pressed ? 0.3 : (root.hovered ? 0.18 : 0)
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "#0C0E12"
        border.width: 2
        border.color: root.cycling ? Qt.hsla(root.hue, 0.9, 0.58, 1) : Theme.primary
    }
    Rectangle {
        anchors.centerIn: parent
        width: parent.width * 0.34
        height: width
        radius: width / 2
        color: "#FFFFFF"
    }
}
