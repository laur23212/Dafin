import QtQuick
import Drift

// Dafin: the header's Tools menu, for the selected clip and the timeline. Grouped like Filmora's
// (Video, Audio, Speed, colour, then splitting and the wider tools).
EditorHeaderMenuButton {
    id: toolsButton
    readonly property bool hasClip: EditorState.selectedClip >= 0
    readonly property var clip: hasClip ? (EditorState.selectedClipData || {}) : ({})
    readonly property string kind: clip.kind || ""
    readonly property bool retimable: kind === "video" || kind === "audio" || kind === "composite"
    readonly property bool overClip: hasClip && EditorState.playheadSeconds >= (clip.start || 0)
                                     && EditorState.playheadSeconds < (clip.start || 0) + (clip.duration || 0)
    property bool reversed: false
    property bool speedControlShown: false
    property bool canRemoveSilence: false

    glyph: Theme.icons.sliders
    text: qsTr("Tools")
    onAboutToShow: {
        const track = EditorState.selectedTrack
        const index = EditorState.selectedClip
        reversed = hasClip && !!(EditorState.clipAt(track, index) || {}).reverse
        speedControlShown = retimable && EditorState.speedControlVisible(track, index)
        canRemoveSilence = hasClip && EditorState.audioAlign.canRemoveSilence(track, index)
    }

    function openSpeedPage(page) {
        ShellBridge.speedPageRequest = page
        Qt.callLater(() => ShellBridge.navigate("panel:properties.speed"))
    }

    ThemedContextMenu {
        title: qsTr("Video")
        implicitWidth: 270

        EditorHeaderMenuItem {
            text: qsTr("Crop…")
            enabled: toolsButton.kind === "video" || toolsButton.kind === "image"
            onTriggered: ShellBridge.main.openCrop(EditorState.selectedTrack, EditorState.selectedClip)
        }
        EditorHeaderMenuItem {
            text: qsTr("Enhance video…")
            enabled: toolsButton.kind === "video"
            onTriggered: ShellBridge.main.openRestore(EditorState.selectedTrack, EditorState.selectedClip)
        }
        EditorHeaderMenuItem {
            text: qsTr("Chroma key")
            actionId: "chromaKey"
            enabled: toolsButton.kind === "video" || toolsButton.kind === "image"
        }
        EditorHeaderMenuItem { text: qsTr("Motion tracking"); actionId: "motionTrack" }
        EditorHeaderMenuItem {
            text: toolsButton.reversed ? qsTr("Play forward") : qsTr("Reverse")
            enabled: toolsButton.kind === "video" || toolsButton.kind === "audio"
            onTriggered: {
                if (toolsButton.reversed)
                    EditorState.setClipReverse(EditorState.selectedTrack, EditorState.selectedClip, false)
                else
                    EditorState.requestClipReverse(EditorState.selectedTrack, EditorState.selectedClip)
            }
        }
    }
    ThemedContextMenu {
        title: qsTr("Audio")
        implicitWidth: 310

        EditorHeaderMenuItem {
            text: qsTr("Show audio on separate track")
            actionId: "separateAudio"
            enabled: EditorState.separateAudioAvailable
        }
        EditorHeaderMenuItem {
            text: qsTr("Remove silence")
            enabled: toolsButton.canRemoveSilence && !EditorState.audioAlign.running
            onTriggered: EditorState.audioAlign.removeSilence(EditorState.selectedTrack, EditorState.selectedClip)
        }
        EditorHeaderMenuItem {
            text: qsTr("Sync audio")
            actionId: "syncAudio"
            enabled: toolsButton.hasClip && !EditorState.audioAlign.running
        }
        EditorHeaderMenuItem { text: qsTr("Beat markers"); actionId: "beatMarkers"; enabled: toolsButton.hasClip }
        EditorHeaderMenuItem { text: qsTr("Auto ducking"); actionId: "autoDuck"; enabled: toolsButton.hasClip }
        ThemedMenuSeparator { }
        EditorHeaderMenuItem { text: qsTr("Link clips"); actionId: "link"; enabled: EditorState.linkAvailable }
        EditorHeaderMenuItem { text: qsTr("Unlink clips"); actionId: "unlink"; enabled: EditorState.unlinkAvailable }
    }
    ThemedContextMenu {
        title: qsTr("Speed")
        implicitWidth: 270
        enabled: toolsButton.retimable

        EditorHeaderMenuItem {
            text: qsTr("Uniform speed")
            onTriggered: toolsButton.openSpeedPage("uniform")
        }
        EditorHeaderMenuItem {
            text: qsTr("Speed ramping")
            enabled: toolsButton.kind !== "composite"
            onTriggered: toolsButton.openSpeedPage("ramping")
        }
        EditorHeaderMenuItem {
            text: toolsButton.speedControlShown ? qsTr("Hide speed control") : qsTr("Show speed control")
            onTriggered: EditorState.setSpeedControlVisible(EditorState.selectedTrack, EditorState.selectedClip,
                                                            !toolsButton.speedControlShown)
        }
        EditorHeaderMenuItem {
            text: qsTr("Add freeze frame")
            enabled: toolsButton.kind === "video" && toolsButton.overClip
            onTriggered: EditorState.insertFreezeFrame(EditorState.selectedTrack, EditorState.selectedClip, 5.0)
        }
    }
    EditorHeaderMenuItem {
        text: qsTr("Color grade…")
        enabled: toolsButton.hasClip && toolsButton.kind !== "audio" && toolsButton.kind !== "subtitle"
        onTriggered: Workspaces.activeId = "color"
    }
    ThemedMenuSeparator { }
    EditorHeaderMenuItem { text: qsTr("Split at playhead"); actionId: "split" }
    EditorHeaderMenuItem { text: qsTr("Merge clips"); actionId: "merge"; enabled: EditorState.mergeAvailable }
    EditorHeaderMenuItem { text: qsTr("Add keyframe"); actionId: "addKeyframe"; enabled: toolsButton.hasClip }
    ThemedMenuSeparator { }
    EditorHeaderMenuItem {
        text: qsTr("Auto captions…")
        onTriggered: ShellBridge.navigate("panel:assets.subtitles")
    }
    EditorHeaderMenuItem { text: qsTr("Multicam…"); onTriggered: ShellBridge.main.openMulticam() }
}
