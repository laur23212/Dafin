pragma ComponentBehavior: Bound
import QtQuick
import Drift

// Dafin: the camera's keyframe lane under a Scene Title on the timeline: a diamond for every time the camera
// has a key, a bar for each eased segment between them. Drag a diamond sideways to retime it (every camera
// key at that time moves together, one undo step); click one to put the playhead there. The lane is only
// as wide as the title's clip: `pixelsPerSecond` is the timeline's zoom and `originX` where the title's second 0 is.
Item {
    id: root

    property real pixelsPerSecond: 100
    // Where the title's own second 0 sits, in x.
    property real originX: 0
    // The owner turns the lane on for the selected clip only (the lane reads the selected Scene Title).
    property bool active: true

    SceneContext { id: ctx }

    visible: root.active && ctx.isScene && ctx.hasCamera && lane.times !== undefined && lane.times.length > 0
    height: 18

    readonly property var lane: { void ctx.rev; return ctx.ask("cameraLane", ({})) || ({}) }
    readonly property var times: lane.times || []

    Repeater {
        model: root.lane.segments || []
        delegate: Rectangle {
            required property var modelData
            x: root.originX + modelData.t0 * root.pixelsPerSecond
            width: Math.max(2, (modelData.t1 - modelData.t0) * root.pixelsPerSecond)
            y: 7
            height: 4
            radius: 2
            color: Theme.accent
            opacity: 0.55
            ThemedToolTip { visible: segHover.hovered; text: qsTr("%1: eased from %2 s to %3 s").arg(modelData.property).arg(modelData.t0.toFixed(2)).arg(modelData.t1.toFixed(2)) }
            HoverHandler { id: segHover }
        }
    }

    Repeater {
        model: root.times
        delegate: Rectangle {
            id: key
            required property real modelData
            required property int index
            property real live: 0
            x: root.originX + (modelData + live) * root.pixelsPerSecond - 6
            y: 3
            width: 12; height: 12
            rotation: 45
            color: dragH.active ? Theme.accent : Theme.panelForeground
            border.width: 1
            border.color: Theme.accent
            activeFocusOnTab: true
            Keys.onLeftPressed: ctx.run("retime_camera_keys", { from: modelData, to: Math.max(0, modelData - 1 / 25) })
            Keys.onRightPressed: ctx.run("retime_camera_keys", { from: modelData, to: Math.min(ctx.duration, modelData + 1 / 25) })
            TapHandler { onTapped: EditorState.playheadSeconds = (Number(ctx.data.start) || 0) + key.modelData }
            DragHandler {
                id: dragH
                target: null
                xAxis.enabled: true
                yAxis.enabled: false
                cursorShape: Qt.SizeHorCursor
                onTranslationChanged: if (active) key.live = translation.x / root.pixelsPerSecond
                onActiveChanged: {
                    if (active) return
                    const to = Math.max(0, Math.min(ctx.duration, key.modelData + key.live))
                    key.live = 0
                    if (Math.abs(to - key.modelData) > 1e-3)
                        ctx.run("retime_camera_keys", { from: key.modelData, to: to })
                }
            }
            ThemedToolTip { visible: keyHover.hovered; text: qsTr("Camera key at %1 s. Drag to retime it; arrow keys nudge one frame.").arg(key.modelData.toFixed(2)) }
            HoverHandler { id: keyHover }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Camera key at %1 seconds").arg(modelData.toFixed(2))
        }
    }
}
