import QtQuick
import Drift

// Dafin Premium: a panel is a rounded card with the navy gradient of the update window and a
// thin blue-grey border. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    radius: control && control.radius !== undefined ? control.radius : Theme.radiusMd
    border.width: control && control.border ? control.border.width : 1
    border.color: control && control.border ? control.border.color : Theme.panelBorder
    // Light Premium themes keep the card almost flat: the dark gradient would turn white grey.
    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"
    gradient: Gradient {
        GradientStop { position: 0.0; color: root.lightLook ? Theme.panelBackground : Qt.lighter(Theme.panelBackground, 1.08) }
        GradientStop { position: 1.0; color: root.lightLook ? Theme.panelBackground : Qt.darker(Theme.panelBackground, 1.1) }
    }

    // Light themes: a soft, short shadow lifts the card off the page, so the hairline can stay faint.
    Repeater {
        model: root.lightLook ? 4 : 0
        delegate: Rectangle {
            required property int index
            readonly property real spread: index + 1
            z: -1
            x: -spread
            y: -spread + 2
            width: root.width + 2 * spread
            height: root.height + 2 * spread
            radius: root.radius + spread
            color: "#101828"
            opacity: 0.016
        }
    }
}
