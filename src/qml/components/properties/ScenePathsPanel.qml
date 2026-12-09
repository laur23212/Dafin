import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: the shapes of a Scene Title (docs/scene-titles.md, "Shapes and operators (v2)"), inside the
// Template tab. Beginner first: the Pen button and four presets (Radial Burst, Grid, Trail, Ripple) come
// first; the numbers sit under "More". The preview redraws on every change (the painter is the
// preview), and each change is one undo step. No dialogs. Every control is also an MCP tool (scene_*).
Column {
    id: root

    property int rev: 0
    readonly property int track: EditorState.selectedTrack
    readonly property int clip: EditorState.selectedClip
    readonly property var doc: {
        void root.rev
        void EditorState.tracksRevision
        const r = EditorState.sceneDocument(root.track, root.clip)
        return r.ok ? r.document : ({ "actors": [] })
    }
    readonly property var paths: (doc.actors || []).filter(a => a.type === "path")
    readonly property string pathId: EditorState.scenePathId
    readonly property var actor: paths.find(a => a.id === pathId) || null
    readonly property var operators: actor ? (actor.operators || []) : []
    readonly property var stroke: actor ? (actor.stroke || ({})) : ({})
    property bool showMore: false
    property bool showAdd: false
    property string lastError: ""

    function run(r) {
        root.lastError = r.ok ? "" : (r.error || "")
        root.rev++
        return r.ok
    }
    function hexOf(v) {
        if (typeof v === "string" && /^#[0-9a-fA-F]{6}$/.test(v))
            return v
        if (Array.isArray(v) && v.length >= 3) {
            const h = n => ("0" + Math.max(0, Math.min(255, Math.round(n))).toString(16)).slice(-2)
            return "#" + h(v[0]) + h(v[1]) + h(v[2])
        }
        return "#ffffff"
    }
    function sceneHex(value) {
        const c = Qt.color(value)
        const h = n => ("0" + Math.round(n * 255).toString(16)).slice(-2)
        return "#" + h(c.r) + h(c.g) + h(c.b)
    }
    function setStroke(patch) { run(EditorState.sceneSetPathStroke(root.track, root.clip, root.pathId, patch)) }
    function setOp(i, patch) { run(EditorState.sceneSetOperator(root.track, root.clip, root.pathId, i, patch)) }

    spacing: Theme.spacingMd
    width: parent ? parent.width : 300

    Connections {
        target: EditorState
        function onSelectionChanged() { root.rev++ }
        function onTracksChanged() { root.rev++ }
    }

    ThemedLabel { text: qsTr("Shapes") }

    ThemedButton {
        width: parent.width
        glyph: Theme.icons.pencil
        text: EditorState.scenePenActive ? qsTr("Pen: click the preview (Enter to finish)") : qsTr("Pen tool")
        variant: EditorState.scenePenActive ? "primary" : "secondary"
        tooltip: qsTr("Click on the preview to put points. Click the first point to close the shape, or press Enter to leave it open. Esc cancels.")
        onClicked: EditorState.scenePenActive = !EditorState.scenePenActive
    }

    // empty state
    ThemedLabel {
        width: parent.width
        size: "sm"
        opacity: 0.8
        wrapMode: Text.WordWrap
        visible: root.paths.length === 0
        text: qsTr("No shapes yet. Press the Pen tool, then click on the preview to draw a line or a shape.")
    }

    // the title's paths
    Flow {
        width: parent.width
        spacing: Theme.spacingSm
        visible: root.paths.length > 0
        Repeater {
            model: root.paths.length
            delegate: ThemedButton {
                required property int index
                readonly property string pid: root.paths[index].id
                text: pid
                variant: pid === root.pathId ? "primary" : "ghost"
                tooltip: qsTr("Edit this shape on the preview")
                onClicked: EditorState.scenePathId = pid
            }
        }
    }

    ThemedLabel {
        width: parent.width
        size: "sm"
        wrapMode: Text.WordWrap
        visible: root.lastError !== ""
        color: Theme.destructive
        text: root.lastError
    }

    // ----- the selected shape ------------------------------------------------------------------
    Column {
        width: parent.width
        spacing: Theme.spacingMd
        visible: root.actor !== null

        ThemedLabel { text: qsTr("Look") }
        Row {
            spacing: Theme.spacingSm
            ColorSwatchField {
                hex: root.hexOf(root.stroke.color)
                tooltip: qsTr("The line's colour")
                onEdited: value => root.setStroke({ "color": root.sceneHex(value) })
            }
            ThemedNumberField {
                width: 90
                from: 0; to: 400; decimals: 1
                readonly property real stored: Number(root.stroke.width) || 0
                onStoredChanged: if (!activeFocus) value = stored
                Component.onCompleted: value = stored
                onEdited: v => root.setStroke({ "width": v })
            }
            ThemedButton {
                text: root.actor && root.actor.closed ? qsTr("Open it") : qsTr("Close it")
                tooltip: qsTr("A closed shape joins its last point to the first, and can be filled.")
                onClicked: root.run(EditorState.sceneSetPathClosed(root.track, root.clip, root.pathId, !(root.actor && root.actor.closed)))
            }
        }
        Row {
            spacing: Theme.spacingSm
            visible: root.actor && root.actor.closed
            ColorSwatchField {
                hex: root.hexOf(root.actor ? root.actor.fill : "")
                tooltip: qsTr("Fill the inside of the shape")
                onEdited: value => root.run(EditorState.sceneSetPathFill(root.track, root.clip, root.pathId, root.sceneHex(value)))
            }
            ThemedButton {
                variant: "ghost"
                text: qsTr("No fill")
                tooltip: qsTr("Remove the fill")
                onClicked: root.run(EditorState.sceneSetPathFill(root.track, root.clip, root.pathId, null))
            }
        }

        ThemedLabel { text: qsTr("Draw on") }
        Row {
            spacing: Theme.spacingSm
            ThemedButton {
                text: qsTr("Draw it on")
                tooltip: qsTr("The line draws itself from its first point to its last over one second.")
                onClicked: root.run(EditorState.sceneSetPathDrawOn(root.track, root.clip, root.pathId, 0.0, 1.0))
            }
            ThemedButton {
                variant: "ghost"
                text: qsTr("Show it all")
                tooltip: qsTr("Show the whole line from the start (no trim).")
                onClicked: root.run(EditorState.sceneSetPathTrim(root.track, root.clip, root.pathId, 0.0, 1.0, 0.0))
            }
        }

        // ----- operators: presets first ---------------------------------------------------------
        ThemedLabel { text: qsTr("Repeat") }
        Flow {
            width: parent.width
            spacing: Theme.spacingSm
            ThemedButton {
                text: qsTr("Radial Burst")
                tooltip: qsTr("12 copies turned round the middle, each a little fainter.")
                onClicked: root.run(EditorState.sceneApplyOperatorPreset(root.track, root.clip, root.pathId, "radialBurst"))
            }
            ThemedButton {
                text: qsTr("Grid")
                tooltip: qsTr("6 across and 4 down.")
                onClicked: root.run(EditorState.sceneApplyOperatorPreset(root.track, root.clip, root.pathId, "grid"))
            }
            ThemedButton {
                text: qsTr("Trail")
                tooltip: qsTr("10 smaller, fainter copies trailing behind the shape.")
                onClicked: root.run(EditorState.sceneApplyOperatorPreset(root.track, root.clip, root.pathId, "trail"))
            }
            ThemedButton {
                text: qsTr("Ripple")
                tooltip: qsTr("5 rings that grow outward and fade, animated.")
                onClicked: root.run(EditorState.sceneApplyOperatorPreset(root.track, root.clip, root.pathId, "ripple"))
            }
        }
        ThemedLabel {
            width: parent.width
            size: "sm"
            opacity: 0.8
            wrapMode: Text.WordWrap
            visible: root.operators.length === 0
            text: qsTr("Pick a preset, or add an operator below. Drag the dots on the preview to change the spacing and the turn.")
        }

        ThemedButton {
            text: qsTr("Add operator")
            tooltip: qsTr("Repeater makes copies, Offset grows or shrinks the shape, Merge combines overlapping shapes.")
            onClicked: root.showAdd = !root.showAdd
        }
        Column {
            width: parent.width
            spacing: Theme.spacingSm
            visible: root.showAdd
            ThemedButton {
                text: qsTr("Repeater")
                tooltip: qsTr("Make copies of the shape, each moved, turned or scaled a little more.")
                onClicked: { root.run(EditorState.sceneAddOperator(root.track, root.clip, root.pathId, "repeater", ({}))); root.showAdd = false }
            }
            ThemedButton {
                text: qsTr("Offset")
                tooltip: qsTr("Grow or shrink a closed shape evenly. Positive grows.")
                onClicked: { root.run(EditorState.sceneAddOperator(root.track, root.clip, root.pathId, "offsetPath", ({}))); root.showAdd = false }
            }
            ThemedButton {
                text: qsTr("Merge")
                tooltip: qsTr("Combine the shapes of a compound path: add, subtract, intersect or exclude.")
                onClicked: { root.run(EditorState.sceneAddOperator(root.track, root.clip, root.pathId, "mergePaths", ({}))); root.showAdd = false }
            }
        }

        // one row per operator
        Repeater {
            model: root.operators.length
            delegate: Column {
                id: opRow
                required property int index
                readonly property var op: root.operators[index] || ({})
                width: root.width
                spacing: Theme.spacingSm
                Row {
                    spacing: Theme.spacingSm
                    ThemedLabel {
                        text: opRow.op.type === "repeater" ? qsTr("Repeater")
                              : opRow.op.type === "offsetPath" ? qsTr("Offset") : qsTr("Merge")
                    }
                    ThemedButton {
                        variant: "ghost"
                        glyph: Theme.icons.x
                        tooltip: qsTr("Remove this operator")
                        onClicked: root.run(EditorState.sceneRemoveOperator(root.track, root.clip, root.pathId, opRow.index))
                    }
                }
                Row {
                    spacing: Theme.spacingSm
                    visible: opRow.op.type === "repeater"
                    ThemedLabel { text: qsTr("Copies") }
                    ThemedNumberField {
                        width: 80; from: 1; to: 256; decimals: 0
                        readonly property real stored: Number(opRow.op.count) || 1
                        onStoredChanged: if (!activeFocus) value = stored
                        Component.onCompleted: value = stored
                        onEdited: v => root.setOp(opRow.index, { "count": Math.round(v) })
                    }
                }
                Row {
                    spacing: Theme.spacingSm
                    visible: opRow.op.type === "offsetPath"
                    ThemedLabel { text: qsTr("Amount") }
                    ThemedNumberField {
                        width: 90; from: -400; to: 400; decimals: 1
                        readonly property real stored: Number(opRow.op.amount) || 0
                        onStoredChanged: if (!activeFocus) value = stored
                        Component.onCompleted: value = stored
                        onEdited: v => root.setOp(opRow.index, { "amount": v })
                    }
                }
                // More: the numbers behind the dots on the preview
                Column {
                    width: parent.width
                    spacing: Theme.spacingSm
                    visible: root.showMore && opRow.op.type === "repeater"
                    Repeater {
                        model: [
                            { "key": "rotationStepDeg", "label": qsTr("Turn per copy (degrees)"), "min": -360, "max": 360 },
                            { "key": "scaleStep", "label": qsTr("Size change per copy"), "min": -1, "max": 1 },
                            { "key": "opacityStep", "label": qsTr("Fade per copy"), "min": -1, "max": 1 }
                        ]
                        delegate: Row {
                            id: nr
                            required property var modelData
                            spacing: Theme.spacingSm
                            ThemedLabel { text: nr.modelData.label }
                            ThemedNumberField {
                                width: 90; from: nr.modelData.min; to: nr.modelData.max; decimals: 2
                                readonly property real stored: Number(opRow.op[nr.modelData.key]) || 0
                                onStoredChanged: if (!activeFocus) value = stored
                                Component.onCompleted: value = stored
                                onEdited: v => { const p = {}; p[nr.modelData.key] = v; root.setOp(opRow.index, p) }
                            }
                        }
                    }
                }
            }
        }

        Row {
            spacing: Theme.spacingSm
            ThemedButton {
                variant: "ghost"
                text: root.showMore ? qsTr("Fewer options") : qsTr("More")
                tooltip: qsTr("Show the exact numbers: turn, size and fade per copy.")
                onClicked: root.showMore = !root.showMore
            }
            ThemedButton {
                variant: "ghost"
                glyph: Theme.icons.reset
                text: qsTr("Reset repeats")
                tooltip: qsTr("Remove every operator and go back to the plain shape.")
                visible: root.operators.length > 0
                onClicked: root.run(EditorState.sceneClearOperators(root.track, root.clip, root.pathId))
            }
        }
        Row {
            spacing: Theme.spacingSm
            visible: root.showMore
            ThemedButton {
                variant: "ghost"
                text: qsTr("Dotted")
                tooltip: qsTr("Dots along the line (round caps).")
                onClicked: root.setStroke({ "dash": [1, 26], "cap": "round" })
            }
            ThemedButton {
                variant: "ghost"
                text: qsTr("Solid")
                tooltip: qsTr("A plain unbroken line.")
                onClicked: root.setStroke({ "dash": null })
            }
            ThemedButton {
                variant: "ghost"
                glyph: Theme.icons.reset
                text: qsTr("Reset look")
                tooltip: qsTr("Back to a white 8 px round line with no dashes.")
                onClicked: root.setStroke({ "color": "WHITE", "width": 8, "cap": "round", "join": "round", "dash": null, "dashOffset": null, "miterLimit": null })
            }
        }
    }
}
