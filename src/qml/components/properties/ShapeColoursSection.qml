import QtQuick
import Drift

// Dafin: the shape's two everyday colours, fill and outline, as one-click swatches at the top of
// the shape inspector. It only edits the layers listed below it (the front-most one of each kind,
// added when the shape has none), so gradients, shadows and keyframes stay where they were.
Column {
    id: root

    property var layers: []

    spacing: Theme.spacingLg

    // The front-most visible layer of a kind, else the front-most hidden one. Layers are stored
    // back to front.
    function layerOf(kind) {
        let hidden = null
        for (let i = root.layers.length - 1; i >= 0; --i) {
            const layer = root.layers[i]
            if (layer.kind !== kind)
                continue
            if (layer.enabled !== false)
                return layer
            hidden = hidden || layer
        }
        return hidden
    }
    function pick(kind, hex) {
        const layer = root.layerOf(kind)
        const id = layer ? layer.id
                         : EditorState.addStyleLayer(EditorState.selectedTrack, EditorState.selectedClip, kind)
        if (!id)
            return
        const patch = { "enabled": true, "paint": { "kind": "solid", "color": hex } }
        if (kind === "stroke" && layer && !(Number(layer.width) > 0))
            patch.width = 4
        EditorState.setStyleLayer(EditorState.selectedTrack, EditorState.selectedClip, id, patch)
    }
    function hide(kind) {
        const ids = root.layers.filter(l => l.kind === kind && l.enabled !== false).map(l => l.id)
        for (let i = 0; i < ids.length; ++i)
            EditorState.setStyleLayer(EditorState.selectedTrack, EditorState.selectedClip, ids[i],
                                      { "enabled": false })
    }

    Repeater {
        model: ["fill", "stroke"]
        delegate: Column {
            id: group

            required property string modelData
            readonly property var styleLayer: root.layerOf(modelData)
            readonly property bool shown: !!styleLayer && styleLayer.enabled !== false
            readonly property string paintKind: (styleLayer && styleLayer.paint && styleLayer.paint.kind) || "solid"
            readonly property string hex: (styleLayer && styleLayer.paint && styleLayer.paint.color) || "#ffffffff"

            width: root.width
            spacing: Theme.spacingSm

            Text {
                width: parent.width
                elide: Text.ElideRight
                text: {
                    const title = group.modelData === "fill" ? qsTr("Fill colour") : qsTr("Outline colour")
                    if (!group.shown)
                        return qsTr("%1 · None").arg(title)
                    if (group.paintKind === "gradient")
                        return qsTr("%1 · Gradient").arg(title)
                    if (group.paintKind === "texture")
                        return qsTr("%1 · Texture").arg(title)
                    if (group.paintKind === "effect")
                        return qsTr("%1 · Effect").arg(title)
                    return title
                }
                color: Theme.c.shapeInspector.foreground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
                font.weight: Font.DemiBold
            }

            ShapeSwatchFlow {
                width: parent.width
                noneName: group.modelData === "fill" ? qsTr("No fill") : qsTr("No outline")
                noneSelected: !group.shown
                currentHex: group.shown && group.paintKind === "solid" ? group.hex : ""
                onNonePicked: root.hide(group.modelData)
                onPicked: hex => root.pick(group.modelData, hex)
            }

            Row {
                spacing: Theme.spacingSm

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Custom")
                    color: Theme.c.shapeInspector.foregroundMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                }
                ColorSwatchField {
                    hex: group.hex
                    tooltip: group.modelData === "fill" ? qsTr("Choose any fill colour")
                                                        : qsTr("Choose any outline colour")
                    onEdited: value => root.pick(group.modelData, value)
                }
            }
        }
    }
}
