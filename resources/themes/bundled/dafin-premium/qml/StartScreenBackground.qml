import QtQuick
import Drift

// Dafin Premium: the start screen (New project / Open) sits on the navy gradient of the update
// window, with a faint green glow in the top corner and a blue one at the bottom. Visual only.
Rectangle {
    id: root
    property var control

    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"
    gradient: Gradient {
        GradientStop { position: 0.0; color: root.lightLook ? Theme.panelBackground : Qt.lighter(Theme.panelBackground, 1.06) }
        GradientStop { position: 1.0; color: root.lightLook ? Theme.appBackground : Qt.darker(Theme.appBackground, 1.1) }
    }

    Rectangle {
        width: Math.min(root.width, root.height) * 0.9
        height: width
        radius: width / 2
        x: -width * 0.35
        y: -height * 0.45
        opacity: root.lightLook ? 0.16 : 0.10
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.primary }
            GradientStop { position: 1.0; color: Qt.alpha(Theme.primary, 0) }
        }
    }
    Rectangle {
        width: Math.min(root.width, root.height) * 0.8
        height: width
        radius: width / 2
        x: root.width - width * 0.6
        y: root.height - height * 0.6
        opacity: root.lightLook ? 0.16 : 0.10
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.exportGlow }
            GradientStop { position: 1.0; color: Qt.alpha(Theme.exportGlow, 0) }
        }
    }
}
