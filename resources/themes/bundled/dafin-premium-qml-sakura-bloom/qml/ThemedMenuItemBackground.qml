import QtQuick
import Drift

// Sakura Bloom (Dafin Premium QML theme): the highlighted row of menus. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool lit: !!(control && control.highlighted === true && control.enabled !== false)

    radius: Theme.c.themedMenuItem.radius
    color: root.lit ? Qt.rgba(Theme.primary.r, Theme.primary.g, Theme.primary.b, 0.14) : "transparent"

    Behavior on color {
        ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }

    // A short bar at the leading edge of the highlighted row.
    Rectangle {
        anchors.left: parent.left
        anchors.leftMargin: 3
        anchors.verticalCenter: parent.verticalCenter
        width: 3
        height: root.lit ? parent.height * 0.5 : 0
        radius: 1.5
        color: Theme.primary
        visible: true
        Behavior on height {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
}
