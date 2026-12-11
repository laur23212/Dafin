import QtQuick
import Drift

// Dafin Premium: the strip under the preview (play, step, fullscreen), a quiet gradient.
// Visual only.
Rectangle {
    id: root
    property var control

    readonly property bool lightLook: ThemeManager.effectiveVariant === "light"
    gradient: Gradient {
        GradientStop { position: 0.0; color: root.lightLook ? Theme.panelBackground : Qt.lighter(Theme.panelBackground, 1.06) }
        GradientStop { position: 1.0; color: root.lightLook ? Qt.darker(Theme.panelBackground, 1.015) : Theme.panelBackground }
    }
}
