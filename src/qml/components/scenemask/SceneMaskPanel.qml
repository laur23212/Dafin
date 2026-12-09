pragma ComponentBehavior: Bound
import QtQuick
import Drift

// Dafin: the masks and the track matte of one layer of a Scene Title (docs/scene-mask-ui.md).
//
// Beginner first: three shape buttons draw on the picture (or press "Add" for a default shape in the layer's
// box), a mask list shows each mask with an eye, an Invert switch and how it combines, and a plain sentence
// says what it does. Soft edge has three presets before the number. Everything else (grow or shrink, rotate,
// opacity, resets, the matte's finer settings) is under "More". "Use layer above as matte" is one button.
// Nothing here is modal; every change is one undo step (Ctrl+Z) and is exactly an MCP tool (set_scene_mask,
// add_scene_mask, set_scene_matte, ...), which the UI and an agent share.
Column {
    id: root

    required property SceneContext ctx
    spacing: Theme.spacingMd

    // ---- which layer and mask ----
    readonly property var layers: {
        void ctx.rev
        return (ctx.ask("layerRows", { t: ctx.t }) || []).filter(r => r.kind === "actor" && r.indent === 0)
    }
    readonly property string actor: {
        const picked = EditorState.preview.sceneMaskActor
        if (picked && layers.some(l => l.id === picked)) return picked
        return layers.length ? layers[0].id : ""
    }
    readonly property var masks: { void ctx.rev; void ctx.t; return actor ? (ctx.ask("maskRows", { actor: actor, t: ctx.t }) || []) : [] }
    readonly property string maskId: {
        const picked = EditorState.preview.sceneMaskId
        if (picked && masks.some(m => m.id === picked)) return picked
        return masks.length ? masks[0].id : ""
    }
    readonly property var sel: masks.find(m => m.id === maskId) || null
    readonly property var matte: { void ctx.rev; return actor ? (ctx.ask("mattePanel", { actor: actor }) || ({ has: false, candidates: [], summary: "" })) : ({ has: false, candidates: [], summary: "" }) }
    property bool more: false
    readonly property string tool: EditorState.preview.sceneTool

    function pick(id) { EditorState.preview.sceneMaskId = id }
    function setProp(property, value) {
        ctx.run("set_scene_mask", { actor: root.actor, mask: root.maskId, property: property, value: value, t: ctx.t, key: ctx.keying })
    }
    function plain(property, value) { // never animated: mode, enabled, invert
        ctx.run("set_scene_mask", { actor: root.actor, mask: root.maskId, property: property, value: value })
    }
    function reset(group) { ctx.run("reset_scene_mask", { actor: root.actor, mask: root.maskId, group: group }) }
    function add(shape) {
        if (ctx.run("add_scene_mask", { actor: root.actor, shape: shape })) {
            EditorState.preview.sceneMaskActor = root.actor
            EditorState.preview.sceneMaskId = ctx.lastInfo.mask
        }
    }
    readonly property var modeNames: [qsTr("Add"), qsTr("Subtract"), qsTr("Intersect")]
    readonly property var modeIds: ["add", "subtract", "intersect"]

    ThemedLabel {
        width: parent.width
        wrapMode: Text.WordWrap
        visible: root.layers.length === 0
        text: qsTr("This title has no layers to mask yet.")
    }

    // ----- layer and shape buttons -----
    Column {
        width: parent.width
        spacing: Theme.spacingSm
        visible: root.layers.length > 0
        ThemedLabel { text: qsTr("Layer") }
        ThemedComboBox {
            objectName: "maskLayerBox"
            width: parent.width
            model: root.layers.map(l => l.id)
            currentIndex: Math.max(0, root.layers.findIndex(l => l.id === root.actor))
            tooltip: qsTr("The layer the masks cut. Masks only hide parts of this one layer.")
            onActivated: i => EditorState.preview.sceneMaskActor = root.layers[i].id
        }
        Row {
            spacing: 4
            IconButton {
                objectName: "maskRect"
                glyph: Theme.icons.square
                active: root.tool === "maskRect"
                tooltip: qsTr("Rectangle: drag on the picture to cut the layer to a box.")
                onClicked: EditorState.preview.sceneTool = root.tool === "maskRect" ? "select" : "maskRect"
            }
            IconButton {
                objectName: "maskEllipse"
                glyph: Theme.icons.circle
                active: root.tool === "maskEllipse"
                tooltip: qsTr("Ellipse: drag on the picture to cut the layer to an oval.")
                onClicked: EditorState.preview.sceneTool = root.tool === "maskEllipse" ? "select" : "maskEllipse"
            }
            IconButton {
                objectName: "maskPath"
                glyph: Theme.icons.pencil
                active: root.tool === "maskPath"
                tooltip: qsTr("Free shape: draw around what should stay. Release to close it.")
                onClicked: EditorState.preview.sceneTool = root.tool === "maskPath" ? "select" : "maskPath"
            }
            IconButton {
                objectName: "maskEdit"
                glyph: Theme.icons.mask
                active: root.tool === "maskEdit"
                enabled: root.masks.length > 0
                tooltip: qsTr("Edit: move the points of the shape, or drag its soft edge.")
                onClicked: EditorState.preview.sceneTool = root.tool === "maskEdit" ? "select" : "maskEdit"
            }
            ThemedButton {
                objectName: "maskAddDefault"
                variant: "ghost"
                glyph: Theme.icons.plus
                text: qsTr("Add")
                tooltip: qsTr("Adds a shape inside the layer's box. It does not change how the layer looks until you move it.")
                onClicked: root.add("ellipse")
            }
        }
    }

    // ----- the empty state -----
    Column {
        objectName: "maskEmpty"
        width: parent.width
        spacing: Theme.spacingSm
        visible: root.layers.length > 0 && root.masks.length === 0
        ThemedLabel {
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("No masks yet. A mask shows only part of a layer. Pick a shape above and draw on the picture, or start from one of these.")
        }
        Row {
            spacing: Theme.spacingSm
            ThemedButton { text: qsTr("Box"); tooltip: qsTr("A rectangle inside the layer."); onClicked: root.add("rect") }
            ThemedButton { text: qsTr("Oval"); tooltip: qsTr("An ellipse inside the layer."); onClicked: root.add("ellipse") }
            ThemedButton { text: qsTr("Free shape"); tooltip: qsTr("A four-point shape you can reshape by dragging its points."); onClicked: root.add("path") }
        }
    }

    // ----- the mask list -----
    Column {
        id: list
        objectName: "maskList"
        width: parent.width
        spacing: 2
        visible: root.masks.length > 0
        Repeater {
            model: root.masks
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                readonly property bool isSel: root.maskId === modelData.id
                width: list.width
                height: 32
                radius: Theme.radiusSm
                color: isSel ? Theme.panelSecondaryBg : "transparent"
                opacity: modelData.enabled ? 1 : 0.55
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    x: 4
                    spacing: 2
                    IconButton {
                        objectName: "maskEye_" + row.modelData.id
                        glyph: row.modelData.enabled ? Theme.icons.eye : Theme.icons.eyeOff
                        tooltip: row.modelData.enabled ? qsTr("Switch this mask off. It stays in the list.") : qsTr("Switch this mask back on.")
                        onClicked: { root.pick(row.modelData.id); root.plain("enabled", !row.modelData.enabled) }
                    }
                    ThemedLabel {
                        width: list.width - 4 * 32 - 112
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: row.modelData.label
                        MouseArea { anchors.fill: parent; onClicked: root.pick(row.modelData.id) }
                    }
                    ThemedComboBox {
                        objectName: "maskMode_" + row.modelData.id
                        width: 104
                        anchors.verticalCenter: parent.verticalCenter
                        enabled: !row.modelData.modeLocked
                        model: root.modeNames
                        currentIndex: Math.max(0, root.modeIds.indexOf(row.modelData.mode))
                        tooltip: row.modelData.modeLocked ? qsTr("The first mask always adds. Later masks can subtract from it or keep only the overlap.")
                                                          : qsTr("Add joins this shape to the masks above it, Subtract cuts it out, Intersect keeps only where they overlap.")
                        onActivated: i => { root.pick(row.modelData.id); root.plain("mode", root.modeIds[i]) }
                    }
                    IconButton {
                        objectName: "maskInvert_" + row.modelData.id
                        glyph: Theme.icons.chevronsRightLeft
                        active: row.modelData.invert
                        tooltip: qsTr("Invert: show everything except this shape.")
                        onClicked: { root.pick(row.modelData.id); root.plain("invert", !row.modelData.invert) }
                    }
                    IconButton {
                        objectName: "maskCopy_" + row.modelData.id
                        glyph: Theme.icons.copy
                        tooltip: qsTr("Duplicate this mask.")
                        onClicked: { if (ctx.run("duplicate_scene_mask", { actor: root.actor, mask: row.modelData.id })) root.pick(ctx.lastInfo.mask) }
                    }
                    IconButton {
                        objectName: "maskDelete_" + row.modelData.id
                        glyph: Theme.icons.trash
                        tooltip: qsTr("Delete this mask.")
                        onClicked: ctx.run("remove_scene_mask", { actor: root.actor, mask: row.modelData.id })
                    }
                }
                TapHandler { onTapped: root.pick(row.modelData.id) }
            }
        }
    }

    // ----- the selected mask -----
    Column {
        id: detail
        objectName: "maskDetail"
        width: parent.width
        spacing: Theme.spacingSm
        visible: root.sel !== null

        ThemedLabel { width: parent.width; wrapMode: Text.WordWrap; text: root.sel ? root.sel.summary : "" }
        Repeater {
            model: root.sel ? root.sel.warnings : []
            delegate: ThemedLabel { required property string modelData; width: detail.width; wrapMode: Text.WordWrap; text: "⚠ " + modelData }
        }

        ThemedLabel { text: qsTr("Soft edge") }
        Row {
            spacing: Theme.spacingSm
            Repeater {
                model: [{ n: qsTr("Hard"), v: 0 }, { n: qsTr("Soft"), v: 20 }, { n: qsTr("Very soft"), v: 60 }]
                delegate: ThemedButton {
                    required property var modelData
                    variant: root.sel && Math.abs(root.sel.feather - modelData.v) < 0.5 ? "secondary" : "ghost"
                    text: modelData.n
                    tooltip: modelData.v === 0 ? qsTr("A sharp edge.") : qsTr("The edge fades out over about %1 pixels.").arg(modelData.v)
                    onClicked: root.setProp("feather", modelData.v)
                }
            }
        }
        SceneField {
            width: parent.width
            label: qsTr("Soft edge (px)")
            tooltip: qsTr("How far the edge fades. You can also drag the round handle on the picture; the dotted line shows how far it reaches.")
            value: root.sel ? root.sel.feather : 0
            from: 0; to: 1000; step: 1; decimals: 1
            onEdited: v => root.setProp("feather", v)
        }

        ThemedButton {
            variant: "ghost"
            text: root.more ? qsTr("Fewer options") : qsTr("More")
            tooltip: qsTr("Grow or shrink the shape, rotate it, change its strength, and reset parts of it.")
            onClicked: root.more = !root.more
        }
        Column {
            visible: root.more
            width: parent.width
            spacing: Theme.spacingSm
            SceneField {
                width: parent.width
                label: qsTr("Grow or shrink (px)")
                tooltip: qsTr("Pushes the edge outward (positive) or inward (negative) without redrawing the shape.")
                value: root.sel ? root.sel.expansion : 0
                from: -2000; to: 2000; step: 1; decimals: 1
                onEdited: v => root.setProp("expansion", v)
            }
            SceneField {
                width: parent.width
                visible: !!root.sel && root.sel.shape !== "path"
                label: qsTr("Rotation (degrees)")
                tooltip: qsTr("Turns the box or oval around its middle.")
                value: root.sel ? root.sel.rotationDeg : 0
                from: -360; to: 360; step: 1; decimals: 1
                onEdited: v => root.setProp("rotationDeg", v)
            }
            SceneField {
                width: parent.width
                label: qsTr("Strength")
                tooltip: qsTr("1 cuts fully. Lower values let some of the hidden part show through.")
                value: root.sel ? root.sel.opacity : 1
                from: 0; to: 1; step: 0.05; decimals: 2
                onEdited: v => root.setProp("opacity", v)
            }
            ThemedLabel {
                width: parent.width
                wrapMode: Text.WordWrap
                visible: !!root.sel && root.sel.keyed.length > 0
                text: qsTr("Animated: %1. A change at another time adds a keyframe.").arg(root.sel ? root.sel.keyed.join(", ") : "")
            }
            Row {
                spacing: Theme.spacingSm
                ThemedButton {
                    variant: "ghost"; text: qsTr("Reset edge")
                    tooltip: qsTr("Sharp edge, no growing or shrinking. Removes their keyframes.")
                    onClicked: root.reset("edge")
                }
                ThemedButton {
                    variant: "ghost"; text: qsTr("Reset blend")
                    tooltip: qsTr("Add, full strength, not inverted, switched on.")
                    onClicked: root.reset("blend")
                }
                ThemedButton {
                    variant: "ghost"; text: qsTr("Reset shape")
                    tooltip: qsTr("A fresh shape in the layer's box.")
                    onClicked: root.reset("shape")
                }
            }
        }
    }

    // ----- the track matte -----
    Column {
        id: matteCol
        objectName: "matteSection"
        width: parent.width
        spacing: Theme.spacingSm
        visible: root.layers.length > 1

        ThemedLabel { text: qsTr("Matte") }
        ThemedLabel { width: parent.width; wrapMode: Text.WordWrap; text: root.matte.summary || "" }
        Row {
            spacing: Theme.spacingSm
            ThemedButton {
                objectName: "useLayerAbove"
                enabled: !!root.matte.above
                text: qsTr("Use layer above as matte")
                tooltip: root.matte.above ? qsTr("Shows this layer only where \"%1\" is drawn, and hides \"%1\" itself.").arg(root.matte.above)
                                          : qsTr("There is no layer above this one.")
                onClicked: ctx.run("set_scene_matte", { actor: root.actor, source: "above", mode: root.matte.has ? root.matte.mode : "alpha" })
            }
            ThemedButton {
                visible: !!root.matte.has
                variant: "ghost"
                text: qsTr("Remove")
                tooltip: qsTr("Stop cutting this layer with a matte.")
                onClicked: ctx.run("clear_scene_matte", { actor: root.actor })
            }
        }
        ThemedComboBox {
            objectName: "matteSource"
            width: parent.width
            model: [qsTr("None")].concat((root.matte.candidates || []).map(c => c.ok ? c.label : c.label + " — " + c.reason))
            currentIndex: {
                if (!root.matte.has) return 0
                const i = (root.matte.candidates || []).findIndex(c => c.id === root.matte.source)
                return i < 0 ? 0 : i + 1
            }
            tooltip: qsTr("Pick any other layer, or a group, to cut this layer with.")
            onActivated: i => {
                if (i === 0) { if (root.matte.has) ctx.run("clear_scene_matte", { actor: root.actor }); return }
                const c = root.matte.candidates[i - 1]
                if (!c.ok) { ctx.lastError = c.reason; return }
                ctx.run("set_scene_matte", { actor: root.actor, source: c.id, mode: root.matte.has ? root.matte.mode : "alpha",
                                             invert: root.matte.has && root.matte.invert, hide_source: root.matte.has ? root.matte.hideSource : true })
            }
        }
        // A small picture of where the matte layer is, against this layer.
        Rectangle {
            objectName: "mattePreview"
            visible: !!root.matte.has && !!root.matte.sourceBox
            width: 120
            height: Math.round(120 * ctx.canvasH / ctx.canvasW)
            color: Theme.panelSecondaryBg
            border.width: 1
            border.color: Theme.panelBorder
            readonly property real k: width / ctx.canvasW
            Rectangle { // the matte layer
                visible: !!root.matte.sourceBox
                x: root.matte.sourceBox ? root.matte.sourceBox[0] * parent.k : 0
                y: root.matte.sourceBox ? root.matte.sourceBox[1] * parent.k : 0
                width: root.matte.sourceBox ? root.matte.sourceBox[2] * parent.k : 0
                height: root.matte.sourceBox ? root.matte.sourceBox[3] * parent.k : 0
                color: Qt.rgba(1, 1, 1, root.matte.mode === "luma" ? 0.9 : 0.55)
                border.width: 1
                border.color: Theme.accent
            }
        }
        Column {
            visible: !!root.matte.has
            width: parent.width
            spacing: Theme.spacingSm
            Row {
                spacing: Theme.spacingSm
                Repeater {
                    model: [{ id: "alpha", n: qsTr("Where it is drawn"), tip: qsTr("The layer shows where the matte layer has anything drawn.") },
                            { id: "luma", n: qsTr("Where it is bright"), tip: qsTr("The layer shows where the matte layer is bright, and fades where it is dark.") }]
                    delegate: ThemedButton {
                        required property var modelData
                        variant: root.matte.mode === modelData.id ? "secondary" : "ghost"
                        text: modelData.n
                        tooltip: modelData.tip
                        onClicked: ctx.run("set_scene_matte", { actor: root.actor, source: root.matte.source, mode: modelData.id,
                                                                invert: root.matte.invert, hide_source: root.matte.hideSource })
                    }
                }
            }
            ThemedCheckBox {
                text: qsTr("Invert the matte")
                checked: !!root.matte.invert
                tooltip: qsTr("Show the layer where the matte is NOT.")
                onToggled: ctx.run("set_scene_matte", { actor: root.actor, source: root.matte.source, mode: root.matte.mode,
                                                        invert: checked, hide_source: root.matte.hideSource })
            }
            ThemedCheckBox {
                visible: root.more
                text: qsTr("Hide the matte layer")
                checked: root.matte.hideSource !== false
                tooltip: qsTr("On: the matte layer is only used for cutting. Off: it is drawn as well.")
                onToggled: ctx.run("set_scene_matte", { actor: root.actor, source: root.matte.source, mode: root.matte.mode,
                                                        invert: root.matte.invert, hide_source: checked })
            }
        }
        Repeater {
            model: root.matte.warnings || []
            delegate: ThemedLabel { required property string modelData; width: matteCol.width; wrapMode: Text.WordWrap; text: "⚠ " + modelData }
        }
    }
}
