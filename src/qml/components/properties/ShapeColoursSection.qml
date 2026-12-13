import QtQuick
import Drift

// Dafin: the shape's two everyday colours, fill and outline, as one-click swatches at the top of
// the shape inspector. It only edits the layers listed below it (the front-most one of each kind,
// added when the shape has none), so gradients, shadows and keyframes stay where they were.
Column {
    id: root

    property var layers: []

    // #AARRGGBB, the form layer paints are stored in.
    readonly property var swatchColours: [
        { "name": qsTr("White"), "hex": "#ffffffff" },
        { "name": qsTr("Grey"), "hex": "#ff9ca3af" },
        { "name": qsTr("Black"), "hex": "#ff000000" },
        { "name": qsTr("Red"), "hex": "#ffff1818" },
        { "name": qsTr("Orange"), "hex": "#ffff7a3d" },
        { "name": qsTr("Yellow"), "hex": "#ffffd60a" },
        { "name": qsTr("Green"), "hex": "#ff4ade80" },
        { "name": qsTr("Cyan"), "hex": "#ff00b5ff" },
        { "name": qsTr("Blue"), "hex": "#ff2563eb" },
        { "name": qsTr("Purple"), "hex": "#ffa061ff" },
        { "name": qsTr("Pink"), "hex": "#ffec4899" },
        { "name": qsTr("Brown"), "hex": "#ff92400e" }
    ]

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

    component Swatch: Rectangle {
        id: swatch

        property string name: ""
        property bool selected: false
        signal picked()

        width: 30
        height: 30
        radius: width / 2
        border.width: selected ? 3 : 1
        border.color: selected || mouse.containsMouse ? Theme.c.shapeInspector.foreground
                                                      : Theme.c.shapeInspector.foregroundMuted
        scale: mouse.containsMouse ? 1.1 : 1
        Accessible.role: Accessible.Button
        Accessible.name: swatch.name
        Accessible.onPressAction: swatch.picked()

        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: swatch.picked()
        }
        // Made on the first hover, like the other swatches' tooltips.
        Loader {
            id: tip
            readonly property bool want: mouse.containsMouse
            property bool made: false
            onWantChanged: if (want) made = true
            active: made
            sourceComponent: Component {
                ThemedToolTip {
                    parent: swatch
                    text: swatch.name
                    Component.onCompleted: visible = Qt.binding(() => tip.want)
                }
            }
        }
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

            Flow {
                width: parent.width
                spacing: 8

                Swatch {
                    name: group.modelData === "fill" ? qsTr("No fill") : qsTr("No outline")
                    color: "transparent"
                    selected: !group.shown
                    onPicked: root.hide(group.modelData)

                    IconGlyph {
                        anchors.centerIn: parent
                        glyph: Theme.icons.x
                        iconSize: 14
                        iconColor: Theme.c.shapeInspector.foreground
                    }
                }
                Repeater {
                    model: root.swatchColours
                    delegate: Swatch {
                        required property var modelData
                        name: modelData.name
                        color: modelData.hex
                        selected: group.shown && group.paintKind === "solid"
                                  && group.hex.toLowerCase() === modelData.hex
                        onPicked: root.pick(group.modelData, modelData.hex)
                    }
                }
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
