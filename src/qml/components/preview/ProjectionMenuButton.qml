pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: the 360° / 180° / VR button in the bar above the picture, beside Video Scopes. It opens a
// tiny menu: Flat video, 360°, 180° and VR 3D. The same options already lived in two places that
// were hard to find: Video › Output (the project's panorama: flat, 360°, 180°, and VR stereo) and
// the Transform tab's "360° sky" switch and VR layout. One pick sets both, so the preview shows the
// video the way the choice says (docs/pilot-keyframe-camera.md, "360°, 180° and VR video"):
//   - the project's output (EditorState.setProjectPanorama), with the frame given the shape the
//     format needs, exactly as Video › Output does it;
//   - the selected video or picture (else the one under the playhead): switched to a 360° sky with
//     that projection, its VR layout read from the file's tags first (EditorState.setClipSky).
// The whole pick is one undo step. When VR is on, VrEyeBar shows the Merged / Both eyes buttons.
IconButton {
    id: root
    objectName: "projectionMenuButton"

    // The project's output, as Video › Output shows it.
    readonly property var info: {
        void EditorState.tracksRevision
        return EditorState.projectPanorama()
    }
    readonly property string mode: info.mode || "flat"
    readonly property bool vr: mode !== "flat" && (info.stereo || "mono") !== "mono"

    glyph: Theme.icons.rotate3d
    active: mode !== "flat"
    tooltip: mode === "flat"
             ? qsTr("360° / 180° / VR view: show the selected video wrapped around you, as a 360° or 180° "
                    + "picture or in VR 3D. Sets the project's output to match.")
             : qsTr("Viewing as %1%2. Click to change.")
                   .arg(mode === "360" ? qsTr("360°") : qsTr("180°"))
                   .arg(vr ? qsTr(" · VR 3D") : "")
    onClicked: menu.popup(root, 0, root.height)

    // The video or picture a choice applies to: the selected one, else the one under the playhead.
    function targetId() {
        const selected = EditorState.selectedClipData
        if (selected && selected.id && (selected.kind === "video" || selected.kind === "image"))
            return selected.id
        const under = EditorState.activeVideoClipAtPlayhead()
        if (under && under.id && (under.kind === "video" || under.kind === "image"))
            return under.id
        return ""
    }

    // An edit can add a lane row and shift every index below it, so a clip is found again by id.
    function locate(id) {
        if (id === "")
            return null
        const at = EditorState.locateClip(id)
        return at && at.length === 2 ? { "track": at[0], "clip": at[1] } : null
    }

    // The layout a VR picture of this shape most likely has: 360° is 1:1 top-bottom or 4:1
    // side-by-side, 180° is 1:2 top-bottom or 2:1 side-by-side (the shapes the export warns about).
    function guessStereo(projection, width, height) {
        if (!(width > 0) || !(height > 0))
            return "top-bottom"
        const ratio = width / height
        const topBottom = projection === "180" ? 0.5 : 1
        const sideBySide = projection === "180" ? 2 : 4
        return Math.abs(Math.log(ratio / sideBySide)) < Math.abs(Math.log(ratio / topBottom))
               ? "side-by-side" : "top-bottom"
    }

    // `requestedMode`: "flat", "360", "180", or "" to keep the current one (the VR entry).
    // `vrIntent`: "on" and "off" are the VR entry's; "keep" leaves VR as it is (a projection pick).
    function choose(requestedMode, vrIntent) {
        const id = targetId()
        let at = locate(id)
        const clip = at ? EditorState.clipAt(at.track, at.clip) : null
        let nextMode = requestedMode
        if (nextMode === "") {
            // VR from a flat project: the projection of the video already wrapped, else VR180.
            if (mode !== "flat")
                nextMode = mode
            else if (at && clip.sky)
                nextMode = EditorState.clipSkyFormat(at.track, at.clip).projection || "180"
            else
                nextMode = "180"
        }

        EditorState.beginEditGroup()
        try {
            let clipStereo = "mono"
            if (at) {
                if (nextMode === "flat") {
                    if (clip.sky)
                        EditorState.setClipSky(at.track, at.clip, false)
                } else {
                    if (!clip.sky) {
                        // Reads the file's 360° / 180° / VR tags (or guesses from its size).
                        EditorState.setClipSky(at.track, at.clip, true)
                        at = locate(id)
                    }
                    if (at) {
                        const have = EditorState.clipSkyFormat(at.track, at.clip)
                        const patch = { "projection": nextMode }
                        if (vrIntent === "off")
                            patch.stereo = "mono"
                        else if (vrIntent === "on" && have.stereo === "mono")
                            patch.stereo = guessStereo(nextMode, clip.sourceWidth, clip.sourceHeight)
                        const set = EditorState.setClipSkyFormat(at.track, at.clip, patch)
                        clipStereo = set.ok ? set.stereo : have.stereo
                    }
                }
            }

            // The project's output. A VR file adopts VR for the project too, so the menu and the
            // eye buttons agree with what is on screen.
            const current = EditorState.projectPanorama()
            let stereo = "mono"
            if (nextMode !== "flat") {
                const wantVr = vrIntent === "on"
                               || (vrIntent === "keep" && (current.stereo !== "mono" || clipStereo !== "mono"))
                if (wantVr)
                    stereo = current.stereo !== "mono" ? current.stereo
                                                       : (clipStereo !== "mono" ? clipStereo : "top-bottom")
            }
            if (EditorState.setProjectPanorama({ "mode": nextMode, "stereo": stereo })) {
                // As Video › Output: the frame takes the shape the format needs, keeping its width.
                const next = EditorState.projectPanorama()
                const size = next.suggestedSize || {}
                if (next.mode !== "flat" && size.width > 0 && size.height > 0
                        && (size.width !== EditorState.projectFile.projectWidth()
                            || size.height !== EditorState.projectFile.projectHeight()))
                    EditorState.projectFile.setProjectResolution(size.width, size.height)
            }
            // The Merged / Both eyes check means nothing without VR, and must not stay on unseen.
            if (stereo === "mono" && EditorState.preview.stereoPreview !== 0)
                EditorState.preview.stereoPreview = 0
        } finally {
            EditorState.endEditGroup(nextMode === "flat" ? qsTr("Flat view") : qsTr("360° / 180° / VR view"))
        }
    }

    ThemedContextMenu {
        id: menu
        implicitWidth: 190

        ThemedMenuItem { text: qsTr("View as"); sectionHeader: true }
        ThemedMenuItem {
            text: qsTr("Flat video")
            icon.name: root.mode === "flat" ? Theme.icons.check : ""
            onTriggered: root.choose("flat", "off")
        }
        ThemedMenuItem {
            text: qsTr("360°")
            icon.name: root.mode === "360" ? Theme.icons.check : ""
            onTriggered: root.choose("360", "keep")
        }
        ThemedMenuItem {
            text: qsTr("180°")
            icon.name: root.mode === "180" ? Theme.icons.check : ""
            onTriggered: root.choose("180", "keep")
        }
        ThemedMenuItem {
            text: qsTr("VR 3D")
            icon.name: root.vr ? Theme.icons.check : ""
            onTriggered: root.choose("", root.vr ? "off" : "on")
        }
    }
}
