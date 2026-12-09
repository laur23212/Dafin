pragma ComponentBehavior: Bound
import QtQuick
import Drift

// Dafin: the Motion section of a Scene Title (docs/scene-fx-ui.md): wiggle, loop, link and delay on any
// animatable property, as small slider panels. There is no code field and no scripting.
//
// Beginner first: pick a property and press Wiggle, Loop or Link. Each starts with sensible numbers for that
// property (a wiggle of a position is 12 px, of a rotation 3 degrees). Every motion is a row with an eye and a
// remove button and a plain sentence ("title position wiggles 2 times a second, up to 12 px."); picking a row
// shows its sliders and a Reset. Delay and the key feel (overshoot, bounce) are under "More". The right-click
// "Add Motion" menu on a property (ScenePropertyMenu) does the same in one click. Nothing is modal; every change
// is one undo step (Ctrl+Z) and is exactly an MCP tool (add_scene_wiggle, set_scene_motion, ...).
Column {
    id: root

    required property SceneContext ctx
    spacing: Theme.spacingMd

    readonly property var state: { void ctx.rev; void ctx.t; return ctx.ask("motionList", { t: ctx.t }) || ({ items: [], properties: [], badges: ({}) }) }
    readonly property var items: state.items || []
    readonly property var properties: state.properties || []
    readonly property string target: {
        if (ctx.motionTarget !== "" && properties.some(p => p.path === ctx.motionTarget)) return ctx.motionTarget
        return properties.length ? properties[0].path : ""
    }
    readonly property var sel: items.find(i => i.id === ctx.motionId) || null
    readonly property var menu: { void ctx.rev; return target ? (ctx.ask("motionMenu", { target: target }) || ({ entries: [] })) : ({ entries: [] }) }
    readonly property var panel: sel ? (ctx.ask("motionPanel", { kind: sel.kind, target: sel.target, id: sel.id }) || null) : null
    property bool more: false
    // Dafin: the Motion Graphics workspace's Simple mode hides "More" (delay, key feel); Pro and the Camera tab show it.
    property bool allowAdvanced: true

    function entry(kind) { return (menu.entries || []).find(e => e.kind === kind) || ({ enabled: false, reason: "" }) }
    function add(kind) {
        const tool = kind === "wiggle" ? "add_scene_wiggle" : kind === "loop" ? "add_scene_loop" : "set_scene_time_offset"
        const args = kind === "delay" ? { target: root.target, seconds: -0.5 } : { target: root.target }
        if (ctx.run(tool, args) && ctx.lastInfo.id)
            ctx.motionId = ctx.lastInfo.id
    }
    function setField(field, value) { if (sel) ctx.run("set_scene_motion", { id: sel.id, field: field, value: value }) }
    // wiggle amounts are one number for every part of the property
    function setAmount(v) {
        if (!sel) return
        const n = Array.isArray(sel.settings.amp) ? sel.settings.amp.length : 1
        setField("amp", n > 1 ? new Array(n).fill(v) : v)
    }

    ScenePickwhip { id: pickwhip; objectName: "pickwhip"; ctx: root.ctx; target: root.target }

    // ----- add -----
    Column {
        width: parent.width
        spacing: Theme.spacingSm
        ThemedLabel { text: qsTr("Property") }
        ThemedComboBox {
            objectName: "motionPropertyBox"
            width: parent.width
            model: root.properties.map(p => p.label + "  (" + p.path + ")")
            currentIndex: Math.max(0, root.properties.findIndex(p => p.path === root.target))
            tooltip: qsTr("The thing to move. You can also right-click a number in the panels above and choose Add Motion.")
            onActivated: i => root.ctx.motionTarget = root.properties[i].path
        }
        Row {
            spacing: Theme.spacingSm
            ThemedButton {
                objectName: "addWiggle"
                glyph: Theme.icons.shuffle
                text: qsTr("Wiggle")
                enabled: root.entry("wiggle").enabled === true
                tooltip: qsTr("Makes it shake a little, in a random but repeatable way.")
                onClicked: root.add("wiggle")
            }
            ThemedButton {
                objectName: "addLoop"
                glyph: Theme.icons.repeat
                text: qsTr("Loop")
                enabled: root.entry("loop").enabled === true
                tooltip: root.entry("loop").enabled ? qsTr("Plays its animation again and again.") : root.entry("loop").reason
                onClicked: root.add("loop")
            }
            ThemedButton {
                objectName: "addLink"
                glyph: Theme.icons.link
                text: qsTr("Link to...")
                tooltip: qsTr("Makes it follow another property. Pick which one from the list.")
                onClicked: pickwhip.open()
            }
        }
    }

    // ----- the empty state -----
    ThemedLabel {
        objectName: "motionEmpty"
        width: parent.width
        wrapMode: Text.WordWrap
        visible: root.items.length === 0
        text: qsTr("No motion yet. Pick a property and press Wiggle, Loop or Link, or right-click a number and choose Add Motion.")
    }

    // ----- the list -----
    Column {
        id: list
        objectName: "motionList"
        width: parent.width
        spacing: 2
        visible: root.items.length > 0
        Repeater {
            model: root.items
            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property bool isSel: root.ctx.motionId === modelData.id
                readonly property bool isFormula: modelData.kind === "formula"
                width: list.width
                height: Math.max(36, label.implicitHeight + 8)
                radius: Theme.radiusSm
                color: isSel ? Theme.panelSecondaryBg : "transparent"
                opacity: modelData.enabled ? 1 : 0.55
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    x: 4
                    spacing: 2
                    IconButton {
                        objectName: "motionEye_" + row.modelData.id
                        glyph: row.modelData.enabled ? Theme.icons.eye : Theme.icons.eyeOff
                        tooltip: row.modelData.enabled ? qsTr("Switch this motion off. It stays in the list.") : qsTr("Switch this motion back on.")
                        onClicked: root.ctx.run("set_scene_motion", { id: row.modelData.id, field: "enabled", value: !row.modelData.enabled })
                    }
                    ThemedLabel {
                        id: label
                        width: list.width - 2 * 32 - 16
                        anchors.verticalCenter: parent.verticalCenter
                        wrapMode: Text.WordWrap
                        text: row.modelData.label
                        MouseArea { anchors.fill: parent; onClicked: root.ctx.motionId = row.modelData.id }
                    }
                    IconButton {
                        objectName: "motionRemove_" + row.modelData.id
                        glyph: Theme.icons.trash
                        tooltip: qsTr("Remove this motion. The property goes back to what its keys say.")
                        onClicked: { if (root.ctx.run("remove_scene_motion", { id: row.modelData.id }) && root.ctx.motionId === row.modelData.id) root.ctx.motionId = "" }
                    }
                }
                TapHandler { onTapped: root.ctx.motionId = row.modelData.id }
            }
        }
    }

    // ----- the selected motion: small panel of sliders -----
    Column {
        id: detail
        objectName: "motionDetail"
        width: parent.width
        spacing: Theme.spacingSm
        visible: root.sel !== null && root.panel !== null && root.panel.ok === true

        ThemedLabel { width: parent.width; wrapMode: Text.WordWrap; text: root.panel ? root.panel.title : "" }
        ThemedLabel {
            width: parent.width
            wrapMode: Text.WordWrap
            visible: root.sel !== null && root.sel.kind === "formula"
            text: qsTr("This is a formula, written by an agent. It has no sliders here; you can switch it off with the eye or remove it.")
        }
        Repeater {
            model: root.panel ? root.panel.sliders : []
            delegate: SceneField {
                required property var modelData
                width: detail.width
                label: modelData.label
                tooltip: modelData.tooltip
                unit: modelData.unit ? " " + modelData.unit : ""
                value: modelData.field === "amp" && root.sel && Array.isArray(root.sel.settings.amp) ? root.sel.settings.amp[0] : modelData.value
                from: modelData.min; to: modelData.max; step: modelData.step
                decimals: modelData.step < 0.1 ? 2 : modelData.step < 1 ? 1 : 0
                onEdited: v => modelData.field === "amp" ? root.setAmount(v) : root.setField(modelData.field, v)
            }
        }
        Repeater {
            model: root.panel ? root.panel.choices : []
            delegate: Column {
                id: choice
                required property var modelData
                width: detail.width
                spacing: 4
                ThemedLabel { text: choice.modelData.label }
                ThemedComboBox {
                    width: parent.width
                    model: choice.modelData.options.map(o => o.label)
                    currentIndex: Math.max(0, choice.modelData.options.findIndex(o => o.id === choice.modelData.value))
                    tooltip: choice.modelData.options.map(o => o.label + ": " + o.tooltip).join(" ")
                    onActivated: i => root.setField(choice.modelData.field, choice.modelData.options[i].id)
                }
            }
        }
        Row {
            spacing: Theme.spacingSm
            ThemedButton {
                objectName: "motionShuffle"
                visible: root.sel !== null && root.sel.kind === "wiggle"
                variant: "ghost"
                glyph: Theme.icons.shuffle
                text: qsTr("Shuffle")
                tooltip: qsTr("Try another random pattern. The same pattern always wiggles the same way.")
                onClicked: root.ctx.run("reroll_scene_wiggle", { id: root.sel.id })
            }
            ThemedButton {
                objectName: "motionReset"
                visible: root.sel !== null && root.sel.kind !== "formula"
                variant: "ghost"
                glyph: Theme.icons.reset
                text: qsTr("Reset")
                tooltip: root.panel ? root.panel.reset : ""
                onClicked: root.ctx.run("reset_scene_motion", { id: root.sel.id })
            }
        }
    }

    // ----- more: delay -----
    ThemedButton {
        visible: root.allowAdvanced
        variant: "ghost"
        text: root.more ? qsTr("Fewer options") : qsTr("More")
        tooltip: qsTr("Delay a property's animation.")
        onClicked: root.more = !root.more
    }
    Row {
        visible: root.more && root.allowAdvanced
        spacing: Theme.spacingSm
        ThemedButton {
            objectName: "addDelay"
            text: qsTr("Delay")
            enabled: root.entry("delay").enabled === true
            tooltip: root.entry("delay").enabled ? qsTr("Starts the animation later (or earlier) without moving its keys.") : root.entry("delay").reason
            onClicked: root.add("delay")
        }
    }
}
