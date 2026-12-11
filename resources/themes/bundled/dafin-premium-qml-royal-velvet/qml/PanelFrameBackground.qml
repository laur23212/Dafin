import QtQuick
import Drift

// Royal Velvet (Dafin Premium QML theme): a panel card. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"
    radius: control && control.radius !== undefined ? control.radius : Theme.radiusMd
    border.width: control && control.border ? control.border.width : 1
    border.color: "#3B2E5C"
    color: "transparent"
    gradient: cardGradient

    Gradient {
        id: cardGradient
        GradientStop { position: 0.0; color: root.lightLook ? Theme.panelBackground : Qt.lighter(Theme.panelBackground, 1.08) }
        GradientStop { position: 1.0; color: root.lightLook ? Qt.darker(Theme.panelBackground, 1.02) : Qt.darker(Theme.panelBackground, 1.1) }
    }

    // A one-pixel light along the top edge, the sheen of a lit card.
    Rectangle {
        visible: true
        anchors.top: parent.top
        anchors.topMargin: 1
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Math.max(2, root.radius * 0.7)
        anchors.rightMargin: Math.max(2, root.radius * 0.7)
        height: 1
        color: root.lightLook ? "#FFFFFF" : Qt.rgba(1, 1, 1, 0.05)
    }

    // A gold hairline just inside the card's top edge.
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.radius
        anchors.rightMargin: root.radius
        height: 1
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#00E8C77A" }
            GradientStop { position: 0.5; color: "#80E8C77A" }
            GradientStop { position: 1.0; color: "#00E8C77A" }
        }
    }
}
