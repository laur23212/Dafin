import QtQuick
import QtMultimedia
import Drift

// Dafin: listen before inserting, shared by the Speech tab and AI › Text to speech. Preview makes a
// take, "Another take" reads the same script differently, Insert puts the chosen one at the
// playhead. Changing the script or a setting starts the takes over.
Column {
    id: root

    property string script: ""
    property string voiceId: ""
    property string language: ""
    property real exaggeration: 0.5
    property var options: ({})

    // The words without marks: a script of only [furious][/furious] has nothing to say.
    readonly property bool hasText: EditorState.tts.plainText(script).trim().length > 0
    readonly property bool busy: EditorState.tts.running || EditorState.voices.encoding
    readonly property string currentKey: JSON.stringify([script.trim(), voiceId, language,
                                                         exaggeration.toFixed(3), options,
                                                         EditorState.tts.pronunciations,
                                                         EditorState.tts.optionsRevision])
    // The settings this view's takes were made with, and whether it is waiting for one.
    property string madeKey: ""
    property bool waiting: false
    property int chosen: 0
    readonly property bool fresh: madeKey === currentKey && EditorState.tts.takes.length > 0
    property string resultText: ""
    property bool resultOk: true

    function play(index) {
        chosen = index
        player.stop()
        player.source = EditorState.tts.takes[index]
        player.play()
    }

    function stop() {
        player.stop()
        player.source = ""
    }

    function make() {
        stop()
        resultText = ""
        madeKey = currentKey
        waiting = true
        if (EditorState.tts.preview(script, voiceId, language, exaggeration, options) === "")
            waiting = false
    }

    spacing: Theme.spacingSm
    Component.onDestruction: player.stop()

    Connections {
        target: EditorState.tts
        function onPreviewReady(url) {
            if (!root.waiting)
                return
            root.waiting = false
            root.play(EditorState.tts.takes.length - 1)
        }
        function onTakesChanged() {
            // Takes made by the other speech panel are not this one's.
            if (!root.waiting)
                root.madeKey = ""
        }
        function onFinished(ok, message) {
            root.waiting = false
            root.resultOk = ok
            root.resultText = message
        }
    }

    MediaPlayer {
        id: player
        audioOutput: AudioOutput {}
    }

    Flow {
        width: root.width
        spacing: Theme.spacingSm
        visible: root.fresh && !EditorState.tts.running

        Repeater {
            model: root.fresh ? EditorState.tts.takes.length : 0

            ThemedChip {
                required property int index
                text: qsTr("Take %1").arg(index + 1)
                selected: root.chosen === index
                tooltip: qsTr("Play this take")
                onClicked: root.play(index)
            }
        }
    }

    Row {
        width: root.width
        spacing: Theme.spacingSm
        visible: !EditorState.tts.running

        ThemedButton {
            readonly property bool playing: player.playbackState === MediaPlayer.PlayingState
            width: (root.width - parent.spacing) / 2
            text: playing ? qsTr("Stop") : (root.fresh ? qsTr("Another take") : qsTr("Preview"))
            variant: "secondary"
            glyph: playing ? Theme.icons.pause : (root.fresh ? Theme.icons.refresh : Theme.icons.play)
            enabled: playing || (root.hasText && !root.busy)
            tooltip: root.fresh ? qsTr("Read it again, a little differently")
                                : qsTr("Hear the voice-over before it goes on the timeline")
            onClicked: playing ? player.stop() : root.make()
        }

        ThemedButton {
            width: (root.width - parent.spacing) / 2
            text: qsTr("Insert")
            variant: "primary"
            glyph: Theme.icons.plus
            enabled: root.hasText && !root.busy
            tooltip: qsTr("Put the voice-over at the playhead, on the first audio track with room")
            onClicked: {
                player.stop()
                root.resultText = ""
                EditorState.tts.insertAtPlayhead(root.script, root.voiceId, root.language,
                                                 root.exaggeration, root.options,
                                                 root.fresh ? root.chosen : -1)
            }
        }
    }

    Row {
        width: root.width
        spacing: Theme.spacingSm
        visible: !EditorState.tts.running

        ThemedButton {
            width: (root.width - parent.spacing) / 2
            text: qsTr("Add to media")
            variant: "secondary"
            glyph: Theme.icons.plus
            enabled: root.hasText && !root.busy
            tooltip: qsTr("Make it an audio file in the media panel, to drag onto the timeline yourself")
            onClicked: {
                player.stop()
                root.resultText = ""
                EditorState.tts.addToMedia(root.script, root.voiceId, root.language, root.exaggeration,
                                           root.options, root.fresh ? root.chosen : -1)
            }
        }

        ThemedButton {
            width: (root.width - parent.spacing) / 2
            text: qsTr("Save file…")
            variant: "secondary"
            enabled: root.fresh && !root.busy
            tooltip: root.fresh ? qsTr("Save the chosen take as an audio file")
                                : qsTr("Press Preview first")
            onClicked: {
                const url = FileDialogs.saveFile(qsTr("Save speech"),
                                                 [qsTr("FLAC audio (*.flac)"), qsTr("WAV audio (*.wav)")],
                                                 "speech", "flac")
                if (url && url.toString() !== "")
                    EditorState.tts.saveTake(root.chosen, url)
            }
        }
    }

    AiHint {
        visible: EditorState.tts.loading && !EditorState.tts.running
        text: qsTr("Loading voice model (first use takes a while)…")
    }

    AiJobStatus {
        running: EditorState.tts.running
        progress: EditorState.tts.progress
        status: EditorState.tts.loading ? qsTr("Loading voice model…") : EditorState.tts.status
        cancelTooltip: qsTr("Stop generating speech")
        onCancelRequested: EditorState.tts.cancel()
    }

    AiHint {
        visible: root.resultText.length > 0 && !EditorState.tts.running
        warning: !root.resultOk
        text: root.resultText
    }
}
