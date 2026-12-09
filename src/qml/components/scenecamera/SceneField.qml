import QtQuick
import Drift

// Dafin: one labelled number with a plain-sentence tooltip. The number scrubs when you drag across it
// (ThemedNumberField), so nobody has to type to change it.
Column {
    id: root

    property string label
    property string tooltip
    property real value: 0
    property real from: -1e9
    property real to: 1e9
    property real step: 1
    property int decimals: 0
    property string unit: ""
    // Add Motion (docs/scene-fx-ui.md): when `motionTarget` names a property ("camera.zoom") and `motionCtx` is the
    // SceneContext, right-clicking the number opens the Add Motion menu and a badge shows what already moves it.
    property string motionTarget: ""
    property var motionCtx: null
    readonly property var motionBadge: {
        if (!motionCtx || motionTarget === "") return []
        const base = motionTarget.replace(/\.[xyz]$/, "")
        const b = motionCtx.ask("motionBadges", ({})) || ({})
        return b[base] || []
    }
    signal edited(real value)

    spacing: 4

    ThemedLabel {
        width: parent.width
        text: root.label + (root.motionBadge.length ? "  \u25C6 " + root.motionBadge.join(", ") : "")
        elide: Text.ElideRight
    }
    ThemedNumberField {
        id: field
        width: parent.width
        from: root.from
        to: root.to
        step: root.step
        decimals: root.decimals
        unit: root.unit
        onEdited: v => root.edited(v)
        Binding on value { value: root.value; when: !field.activeFocus }
        HoverHandler { id: hover }
        TapHandler {
            enabled: root.motionTarget !== "" && root.motionCtx !== null
            acceptedButtons: Qt.RightButton
            onTapped: { propertyMenu.target = root.motionTarget; propertyMenu.popup() }
        }
        ThemedToolTip {
            visible: hover.hovered && root.tooltip.length > 0
            text: root.tooltip
        }
    }

    ScenePropertyMenu {
        id: propertyMenu
        objectName: "propertyMenu"
        ctx: root.motionCtx
    }
}
