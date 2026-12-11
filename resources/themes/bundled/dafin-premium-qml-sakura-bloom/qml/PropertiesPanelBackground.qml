import QtQuick
import Drift

// Sakura Bloom (Dafin Premium QML theme): the properties panel (clear on a phone, where it is a sheet). Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property bool sheet: !!(control && control.sheetMode === true)
    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"
    radius: 0
    border.width: 0
    border.color: Theme.panelBorder
    color: "transparent"
    gradient: root.sheet ? null : cardGradient

    Gradient {
        id: cardGradient
        GradientStop { position: 0.0; color: root.lightLook ? Theme.panelBackground : Qt.lighter(Theme.panelBackground, 1.08) }
        GradientStop { position: 1.0; color: root.lightLook ? Qt.darker(Theme.panelBackground, 1.02) : Qt.darker(Theme.panelBackground, 1.1) }
    }

    // A one-pixel light along the top edge, the sheen of a lit card.
    Rectangle {
        visible: !root.sheet
        anchors.top: parent.top
        anchors.topMargin: 1
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Math.max(2, root.radius * 0.7)
        anchors.rightMargin: Math.max(2, root.radius * 0.7)
        height: 1
        color: root.lightLook ? "#FFFFFF" : Qt.rgba(1, 1, 1, 0.06)
    }

}
