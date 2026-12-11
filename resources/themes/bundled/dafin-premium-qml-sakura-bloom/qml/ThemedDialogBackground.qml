import QtQuick
import Drift

// Sakura Bloom (Dafin Premium QML theme): dialogs and windows made inside Dafin. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"
    radius: Theme.radiusLg
    border.width: 1
    border.color: Theme.panelBorder
    gradient: Gradient {
        GradientStop { position: 0.0; color: Theme.raisedBackground }
        GradientStop { position: 1.0; color: root.lightLook ? Qt.darker(Theme.raisedBackground, 1.03) : Qt.darker(Theme.raisedBackground, 1.45) }
    }

    // Soft shadow: a few faint rounded layers behind the card.
    Repeater {
        model: 6
        delegate: Rectangle {
            required property int index
            readonly property real spread: (index + 1) * 4
            z: -1
            x: -spread
            y: -spread + 6
            width: root.width + 2 * spread
            height: root.height + 2 * spread
            radius: root.radius + spread
            color: "#000000"
            opacity: root.lightLook ? 0.035 : 0.06
        }
    }

    Accessible.role: Accessible.Dialog
    Accessible.name: control && control.title ? control.title : ""

    // The click guard of the standard dialog background: clicks on the card stay on the card.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        preventStealing: true
        onPressed: (mouse) => { mouse.accepted = true }
    }
}
