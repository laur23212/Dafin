import QtQuick
import Drift

// Super 8 (Dafin Premium QML theme): the header under the title bar. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"
    gradient: Gradient {
        GradientStop { position: 0.0; color: root.lightLook ? Theme.panelBackground : Qt.lighter(Theme.panelBackground, 1.0) }
        GradientStop { position: 1.0; color: root.lightLook ? Qt.darker(Theme.panelBackground, 1.025) : Qt.darker(Theme.panelBackground, 1.18) }
    }

    // A strip of sprocket holes along the foot of the header.
    Row {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 2
        anchors.leftMargin: 6
        spacing: 9
        clip: true
        opacity: 0.35
        Repeater {
            model: 160
            delegate: Rectangle {
                width: 5
                height: 3
                radius: 1
                color: Theme.primary
            }
        }
    }
}
