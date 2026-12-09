import QtQuick
import Drift

// Dafin: the selected Scene Title as the camera panels, the preview tools and the timeline lane see it
// (docs/scene-camera-ui.md). Every question goes to EditorState.sceneQuery and every edit to
// EditorState.sceneTool, which run the same core code as the MCP tools, so the UI and an agent cannot
// disagree. One edit is one undo step.
Item {
    id: ctx

    width: 0
    height: 0
    visible: false

    // Bumped when the project or the selection changes, so the properties below are asked again.
    property int rev: 0
    readonly property int track: EditorState.selectedTrack
    readonly property int clip: EditorState.selectedClip
    readonly property var clipData: {
        void ctx.rev
        return EditorState.clipAt(ctx.track, ctx.clip) || ({})
    }
    // True when the selected clip is a Scene Title.
    readonly property bool isScene: {
        void ctx.rev
        return ctx.track >= 0 && EditorState.sceneQuery(ctx.track, ctx.clip, "blurPresets", ({})).ok === true
    }
    readonly property real duration: Number(ctx.clipData.duration) || 0
    // The playhead in the title's own seconds.
    readonly property real t: Math.max(0, Math.min(ctx.duration, EditorState.playheadSeconds - (Number(ctx.clipData.start) || 0)))
    readonly property real canvasW: Math.max(1, EditorState.projectFile.projectWidth())
    readonly property real canvasH: Math.max(1, EditorState.projectFile.projectHeight())

    readonly property var camera: {
        void ctx.rev
        void ctx.t
        return ctx.ask("cameraSummary", { t: ctx.t }) || ({ exists: false })
    }
    readonly property bool hasCamera: ctx.camera.exists === true
    // True while the camera has keys: a change made at another time then records a keyframe.
    readonly property bool recording: ctx.hasCamera && ctx.camera.recording === true
    // True when a change now makes a keyframe at the playhead: the camera already has keys, or the playhead
    // is not at the start of the title. The red "Recording" indicator shows exactly this.
    readonly property bool keying: ctx.recording || ctx.t > 0.001

    // The motion (Add Motion) the panel shows in detail, and the property the next one is added to.
    property string motionId: ""
    property string motionTarget: ""

    // The last refusal, as a sentence for the person; cleared by the next edit that works.
    property string lastError: ""
    // What the last edit reported (warnings, ids, key counts).
    property var lastInfo: ({})

    function ask(name, args) {
        void ctx.rev   // so every binding that asks is asked again after any edit, undo or selection change
        const r = EditorState.sceneQuery(ctx.track, ctx.clip, name, args || ({}))
        return r.ok ? r.value : null
    }
    function run(tool, args) {
        const r = EditorState.sceneTool(ctx.track, ctx.clip, tool, args || ({}))
        ctx.lastError = r.ok ? "" : (r.error || qsTr("That did not work."))
        ctx.lastInfo = r.ok ? (r.info || ({})) : ({})
        return r.ok === true
    }
    function warnings() {
        return Array.isArray(ctx.lastInfo.warnings) ? ctx.lastInfo.warnings : []
    }

    Connections {
        target: EditorState
        function onTracksChanged() { ctx.rev++ }
        function onSelectionChanged() { ctx.rev++ }
    }
}
