import QtQuick
import Drift

// Matrix Rain: panel surface. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    radius: control && control.radius !== undefined ? control.radius : Theme.radiusMd
    border.width: control && control.border ? control.border.width : 1
    border.color: control && control.border ? control.border.color : Theme.panelBorder
    gradient: Gradient {
        GradientStop { position: 0.0; color: Qt.lighter(Theme.panelBackground, 1.1) }
        GradientStop { position: 1.0; color: Theme.panelBackground }
    }

    Item {
        anchors.fill: parent
        anchors.margins: 3
        clip: true
        Repeater {
            model: 4
            delegate: Item {
                required property int index
                readonly property bool right: index % 2 === 1
                readonly property bool lower: index >= 2
                x: right ? parent.width - 10 : 0
                y: lower ? parent.height - 10 : 0
                width: 10
                height: 10
                Rectangle { width: 10; height: 1; y: parent.lower ? 9 : 0; color: Qt.alpha(Theme.primary, 0.7) }
                Rectangle { width: 1; height: 10; x: parent.right ? 9 : 0; color: Qt.alpha(Theme.primary, 0.7) }
            }
        }

    }
}
