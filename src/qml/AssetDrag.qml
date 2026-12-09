pragma Singleton
import QtQuick
import Drift

// Every kind of asset a browser can drag, and the desktop half of dragging one.
//
// The phone lifts cards into TouchDrag; the desktop uses a platform drag (Drag.Automatic), which
// carries a mime type per kind. Both name kinds from the list below, and both drop targets hand
// the kind and payload to AppController::planAssetDrop / dropAsset, so a kind means the same
// thing wherever it lands.
QtObject {
    id: assetDrag

    // media is the asset index as text (and keeps text/plain, which is also how a dropped path
    // arrives); every other kind carries a catalog id.
    readonly property var mimeKeys: ({
        "media": "text/plain",
        "effect": "application/x-drift-effect",
        "audioEffect": "application/x-drift-audio-effect",
        "template": "application/x-drift-effect-template",
        "effectStack": "application/x-drift-effect-stack",
        "transition": "application/x-drift-transition",
        // Dafin: a clip In/Out animation chip; the payload is "animIn:<kind>" or "animOut:<kind>".
        "animation": "application/x-drift-animation",
        "shape": "application/x-drift-shape",
        "mask": "application/x-drift-mask",
        "sticker": "application/x-drift-sticker",
        "emoji": "application/x-drift-emoji",
        "textStyle": "application/x-drift-text-style",
        "adjustment": "application/x-drift-adjustment",
        // Dafin: a .mogrt from the Titles grid; the payload is the template file's path.
        "mogrt": "application/x-dafin-mogrt",
        // Dafin: a split screen card from Templates; the payload is the layout id.
        "splitScreen": "application/x-dafin-split-screen",
        // Dafin: a Scene Title from Titles › Scenes; the payload is the scene id.
        "sceneTitle": "application/x-dafin-scene-title",
        // Dafin: a motion graphic from Media › Motion Graphics; the payload is the asset id.
        "motionGraphic": "application/x-dafin-motion-graphic"
    })
    readonly property string labelKey: "application/x-drift-asset-label"
    // Dafin: an online card not downloaded yet (stock video, music, a sound effect). The mime data
    // carries its key; the catalog item itself rides in `current.item`, because the drop starts
    // the download and needs all of it. Kept out of mimeKeys on purpose: only the timeline takes
    // it, so nothing else (effects on clips, the assets panel) reacts to it.
    readonly property string onlineKey: "application/x-dafin-online"

    // The drag in flight from this app, if any. A platform drop may not see the mime data until
    // release (Wayland withholds it), so targets read the payload from here first.
    property var current: ({ "kind": "", "payload": "", "label": "", "item": null })
    readonly property bool active: current.kind !== ""

    function mimeKey(kind) {
        return mimeKeys[kind] || ""
    }

    function mimeData(kind, payload, label) {
        const data = {}
        data[mimeKey(kind)] = String(payload)
        data[labelKey] = label || ""
        return data
    }

    function allKeys() {
        const keys = []
        for (const kind in mimeKeys)
            keys.push(mimeKeys[kind])
        return keys
    }

    // Keys of the kinds that create a clip rather than act on one.
    function placeableKeys() {
        return ["shape", "sticker", "emoji", "textStyle", "adjustment", "mogrt", "splitScreen", "sceneTitle"].map(k => mimeKeys[k])
    }

    function kindFromKeys(keys) {
        for (const kind in mimeKeys) {
            if (kind !== "media" && keys.indexOf(mimeKeys[kind]) >= 0)
                return kind
        }
        return keys.indexOf("text/plain") >= 0 ? "media" : ""
    }

    function payloadFromDrop(drop, kind) {
        if (current.kind === kind)
            return current.payload
        return drop.getDataAsString(mimeKey(kind))
    }

    function labelFromDrop(drop, kind) {
        if (current.kind === kind)
            return current.label
        return drop.getDataAsString(labelKey)
    }

    // Dafin: a drop handler runs while the platform drag is still open (QDrag::exec), so whatever
    // it does there keeps the drag picture stuck under the pointer until it is done. Drop targets
    // queue the work here instead: the handler returns at once, the drag closes and the landing
    // outline gets painted, and then the clip is made. `action` must not read the drop event (it
    // is gone by then): read what it needs first.
    property var pendingDrops: []
    property Timer dropTimer: Timer {
        interval: 30
        onTriggered: assetDrag.runPendingDrops()
    }

    function afterDrop(action) {
        pendingDrops.push(action)
        dropTimer.restart()
    }

    function runPendingDrops() {
        const actions = pendingDrops
        pendingDrops = []
        const started = Date.now()
        for (let i = 0; i < actions.length; ++i) {
            try {
                actions[i]()
            } catch (error) {
                console.warn("Drop failed:", error)
            }
        }
        // The window cannot draw while this runs, so a slow drop is felt as a hitch after the
        // item is let go. Said once per drop, in the log, with the number to act on. The stages
        // inside it are timed by DRIFT_PERF_LOG=1 (drop.place, edit.finish, edit.tracks).
        const elapsed = Date.now() - started
        if (elapsed >= 100)
            console.warn("Drop took " + elapsed + " ms on the main thread")
    }

    // The urls of a drop, copied out of the event so they outlive it.
    function copyUrls(drop) {
        const urls = []
        if (drop.hasUrls) {
            for (let i = 0; i < drop.urls.length; ++i)
                urls.push(drop.urls[i])
        }
        return urls
    }

    function begin(kind, payload, label, item) {
        current = { "kind": kind, "payload": String(payload), "label": label || "", "item": item || null }
        if (kind === "media")
            EditorState.draggingAssetIndex = Number(payload)
    }

    // Deferred: the drop handler runs after the drag source's active flag drops, and still
    // needs `current` to read the payload.
    function end() {
        Qt.callLater(function() {
            if (assetDrag.current.kind === "media")
                EditorState.draggingAssetIndex = -1
            assetDrag.current = { "kind": "", "payload": "", "label": "", "item": null }
        })
    }
}
