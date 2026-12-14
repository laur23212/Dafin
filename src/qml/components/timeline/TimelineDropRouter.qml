import QtQuick
import Drift

// Drops of every asset kind except media (which keeps its asset-index path) onto a timeline panel.
// Both the desktop and the phone panel own one, and both describe a drop the same way — a kind, a
// payload, and a point in content x / track-column y — so the two cannot drift apart: what a kind
// does where it lands is decided once, in AppController::planAssetDrop.
QtObject {
    id: router

    // TimelinePanel or AndroidTimeline. Reads its track geometry and drives its landing preview.
    required property var panel

    readonly property var placeableClipType: ({
        "shape": "shape", "sticker": "image", "emoji": "image",
        "textStyle": "text", "adjustment": "adjustment", "mogrt": "video", "splitScreen": "video",
        "sceneTitle": "shape", "motionGraphic": "shape"
    })

    // Placeable kinds pick a track the way a media drop does: a row that takes the kind, or the
    // band at a row's edge (or any row that cannot take it) for a new track there. Everything
    // else acts on whatever is under the point.
    function targetAt(kind, columnY) {
        if (!EditorState.isPlaceableDropKind(kind))
            return { "track": panel.trackIndexAtY(columnY), "newTrackIndex": -1 }

        const tracks = panel.tracks
        if (tracks.length === 0)
            return { "track": -1, "newTrackIndex": 0 }
        var cursor = 0
        for (var i = 0; i < tracks.length; i++) {
            if (tracks[i].isAdjustmentLane)
                continue
            const h = panel.trackHeight(i)
            const rowEnd = cursor + h
            if (columnY < rowEnd + Theme.trackGap / 2) {
                if (!EditorState.trackAcceptsDropKind(i, kind))
                    return { "track": -1, "newTrackIndex": columnY < cursor + h / 2 ? i : i + 1 }
                const edge = Math.min(Theme.newTrackHitSlop, h / 4)
                if (i === 0 && columnY < cursor + edge)
                    return { "track": -1, "newTrackIndex": 0 }
                if (columnY >= rowEnd - edge)
                    return { "track": -1, "newTrackIndex": i + 1 }
                return { "track": i, "newTrackIndex": -1 }
            }
            cursor = rowEnd + Theme.trackGap
        }
        return { "track": -1, "newTrackIndex": tracks.length }
    }

    function planAt(kind, payload, contentX, columnY) {
        return landingAt(kind, payload, contentX, columnY).plan
    }

    // Dafin: where a drop at this point lands, snapped. Returns { plan, seconds, guide }: the plan
    // for the snapped start, the start itself and the time snapped to (-1 for none). The hover
    // and the drop both come here, so the clip lands where the outline was: the drop used to
    // place at the raw pointer time while the outline showed the snapped one, a few pixels off,
    // and a drop into a new track never snapped at all.
    //
    // Only a placement (a gap or a new track) snaps. A drop that acts on what is under the
    // pointer (restyling a title, a transition on a cut) reads the raw point, and a snap that
    // would turn a placement into one of those (a start pulled onto the start of a title) is
    // dropped rather than changing what the drop does.
    function landingAt(kind, payload, contentX, columnY) {
        const target = targetAt(kind, columnY)
        const raw = Math.max(0, contentX / panel.pxPerSecond)
        const plan = EditorState.planAssetDrop(kind, String(payload), target.track, raw,
                                               target.newTrackIndex)
        if (!plan.accepted || (plan.mode !== "gap" && plan.mode !== "newTrack"))
            return { "plan": plan, "seconds": raw, "guide": -1 }
        const snapped = panel.snapClipStart(raw, plan.landingDuration || 0)
        if (Math.abs(snapped.start - raw) < 1e-6)
            return { "plan": plan, "seconds": raw, "guide": snapped.guide }
        const snappedPlan = EditorState.planAssetDrop(kind, String(payload), target.track,
                                                      snapped.start, target.newTrackIndex)
        if (!snappedPlan.accepted || snappedPlan.mode !== plan.mode)
            return { "plan": plan, "seconds": raw, "guide": -1 }
        return { "plan": snappedPlan, "seconds": snapped.start, "guide": snapped.guide }
    }

    // Shows where the drop would land and returns whether it would be taken at all.
    function hover(kind, payload, contentX, columnY) {
        const landing = landingAt(kind, payload, contentX, columnY)
        const plan = landing.plan
        if (!plan.accepted) {
            clear()
            return false
        }
        if (plan.mode === "clip" || plan.mode === "junction") {
            panel.clearLandingPreview()
            panel.effectDropTrackIndex = plan.track
            panel.effectDropClipIndex = plan.clip
        } else if (plan.mode === "gap") {
            panel.clearEffectDropHighlight()
            panel.dropCreatesNewTrack = false
            // Already snapped above; shown as it is, with the guide where it snapped.
            panel.dropTrackIndex = plan.track
            panel.dropStartSeconds = plan.landingStart
            panel.dropDurationSeconds = plan.landingDuration
            panel.snapGuideSeconds = landing.guide
        } else if (plan.mode === "newTrack") {
            panel.clearEffectDropHighlight()
            panel.pendingDropKind = placeableClipType[kind] || ""
            panel.dropCreatesNewTrack = true
            panel.dropNewTrackIndex = plan.newTrackIndex
            panel.dropTrackIndex = -1
            panel.dropStartSeconds = plan.landingStart
            panel.dropDurationSeconds = plan.landingDuration
            panel.snapGuideSeconds = landing.guide
        }
        return true
    }

    function drop(kind, payload, label, contentX, columnY) {
        const target = targetAt(kind, columnY)
        // The start the outline showed, snapped the same way (landingAt).
        const seconds = landingAt(kind, payload, contentX, columnY).seconds
        clear()
        const plan = EditorState.dropAsset(kind, String(payload), label || "", target.track,
                                           seconds, target.newTrackIndex)
        if (!plan.accepted && plan.message)
            Toasts.hint(plan.message)
        return plan.accepted
    }

    function clear() {
        panel.clearLandingPreview()
        panel.clearEffectDropHighlight()
        panel.pendingDropKind = ""
    }
}
