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
    signal edited(real value)

    spacing: 4

    ThemedLabel {
        width: parent.width
        text: root.label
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
        ThemedToolTip {
            visible: hover.hovered && root.tooltip.length > 0
            text: root.tooltip
        }
    }
}
