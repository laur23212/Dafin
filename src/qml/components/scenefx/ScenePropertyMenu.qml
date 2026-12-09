pragma ComponentBehavior: Bound
import QtQuick
import Drift

// Dafin: the right-click "Add Motion" menu of one property of a Scene Title (docs/scene-fx-ui.md).
//
// Wiggle, Loop and Link are one click each and use sensible defaults for the property (the sliders to
// refine them are in the Motion section). An entry that cannot work is greyed out with its reason as the
// tooltip, for example "Loop needs movement: key this property at two different times first." Delay is
// under "More". There is no code field: formulas are written by an agent through MCP and show up in the
// Motion section as a plain sentence. Every entry is one undo step and is exactly an MCP tool
// (add_scene_wiggle, add_scene_loop, add_scene_link, set_scene_time_offset, remove_scene_motion).
ThemedContextMenu {
    id: root

    required property var ctx
    property string target: ""
    // Asks the Motion section to open the pick whip for `target` (a link needs a source).
    signal pickwhipRequested(string target)

    property var info: ({ entries: [], existing: [] })
    function entry(kind) { return (info.entries || []).find(e => e.kind === kind) || ({ enabled: false, reason: "", summary: "" }) }
    function show(kind) {
        ctx.motionTarget = root.target
        const tool = kind === "wiggle" ? "add_scene_wiggle" : kind === "loop" ? "add_scene_loop" : "set_scene_time_offset"
        const args = kind === "delay" ? { target: root.target, seconds: -0.5 } : { target: root.target }
        if (ctx.run(tool, args) && ctx.lastInfo.id)
            ctx.motionId = ctx.lastInfo.id
    }

    onAboutToShow: info = (ctx && target !== "") ? (ctx.ask("motionMenu", { target: root.target }) || ({ entries: [], existing: [] })) : ({ entries: [], existing: [] })

    ThemedMenuItem {
        sectionHeader: true
        text: qsTr("Add Motion")
    }
    ThemedMenuItem {
        objectName: "menuWiggle"
        text: qsTr("Wiggle")
        icon.name: Theme.icons.shuffle
        enabled: root.entry("wiggle").enabled === true
        onTriggered: root.show("wiggle")
        ThemedToolTip { visible: parent.hovered; text: root.entry("wiggle").summary }
    }
    ThemedMenuItem {
        objectName: "menuLoop"
        text: qsTr("Loop")
        icon.name: Theme.icons.repeat
        enabled: root.entry("loop").enabled === true
        onTriggered: root.show("loop")
        ThemedToolTip { visible: parent.hovered; text: root.entry("loop").enabled ? root.entry("loop").summary : root.entry("loop").reason }
    }
    ThemedMenuItem {
        objectName: "menuLink"
        text: qsTr("Link to...")
        icon.name: Theme.icons.link
        enabled: root.entry("link").enabled === true
        onTriggered: root.pickwhipRequested(root.target)
        ThemedToolTip { visible: parent.hovered; text: root.entry("link").summary }
    }
    ThemedMenuSeparator {}
    ThemedMenuItem {
        sectionHeader: true
        text: qsTr("More")
    }
    ThemedMenuItem {
        objectName: "menuDelay"
        text: qsTr("Delay")
        enabled: root.entry("delay").enabled === true
        onTriggered: root.show("delay")
        ThemedToolTip { visible: parent.hovered; text: root.entry("delay").enabled ? root.entry("delay").summary : root.entry("delay").reason }
    }
    ThemedMenuSeparator { visible: (root.info.existing || []).length > 0 }
    ThemedMenuItem {
        objectName: "menuRemove"
        visible: (root.info.existing || []).length > 0
        text: qsTr("Remove all motion from this property")
        icon.name: Theme.icons.trash
        onTriggered: ctx.run("remove_scene_motion", { id: root.target })
    }
}
