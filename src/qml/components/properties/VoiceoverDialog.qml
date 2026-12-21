import QtQuick
import QtQuick.Controls.Basic
import Drift
// Speaks every caption of the selected subtitle clip and lays the lines out on new audio tracks.
ThemedDialog {
    id: root

    property int trackIndex: -1
    property int clipIndex: -1

    title: qsTr("Generate voiceover")
    preferredWidth: Theme.dialogWidthMd
    showFooter: false
    closePolicy: EditorState.tts.running ? Popup.NoAutoClose : (Popup.CloseOnEscape | Popup.CloseOnPressOutside)

    function openFor(track, clip) {
        trackIndex = track
        clipIndex = clip
        langBox.currentIndex = Math.max(0, langBox.indexOfValue(EditorState.tts.lastLanguage))
        voiceBox.currentIndex = Math.max(0, voiceBox.indexOfValue(EditorState.tts.lastVoice))
        exaggerationSlider.value = EditorState.tts.lastExaggeration
        open()
    }

    Connections {
        target: EditorState.tts
        function onFinished(ok, message) {
            if (!root.visible)
                return
            root.close()
            AppController.setLastMessage(message, ok ? "success" : "error")
        }
    }

    contentItem: Column {
        spacing: Theme.spacingLg
        width: parent ? parent.width : 360

        ThemedLabel {
            text: qsTr("Voice")
        }

        ThemedComboBox {
            id: voiceBox
            width: parent.width
            enabled: !EditorState.tts.running
            // The engine's own voices (Supertonic) or the voice library (Chatterbox, MOSS).
            model: enginePicker.usesPresets ? enginePicker.presets
                   : (enginePicker.mixedVoices ? enginePicker.mixedList : EditorState.voices)
            textRole: "name"
            valueRole: "id"
            onModelChanged: currentIndex = Math.max(0, indexOfValue(EditorState.tts.lastVoice))
        }

        ThemedLabel {
            text: qsTr("Language")
        }

        ThemedComboBox {
            id: langBox
            width: parent.width
            enabled: !EditorState.tts.running
            textRole: "label"
            valueRole: "code"
            model: {
                void EditorState.tts.engineRevision
                return EditorState.tts.languageOptions()
            }
        }

        SpeechEnginePicker {
            id: enginePicker
            width: parent.width
            language: langBox.currentValue || ""
            editable: !EditorState.tts.running
        }

        ThemedLabel {
            text: qsTr("Expressiveness")
        }

        ThemedSlider {
            id: exaggerationSlider
            width: parent.width
            label: qsTr("Expressiveness")
            from: 0.25
            to: 2.0
            stepSize: 0.05
            enabled: !EditorState.tts.running
        }

        ThemedLabel {
            width: parent.width
            text: qsTr("Higher values sound more dramatic and speak faster")
        }

        ThemedLabel {
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("Each caption is read like a script: tone marks, [pause], pronunciation, and the pace (%1×) and line pause set in the Speech tab.")
                  .arg(Number(EditorState.tts.lastPace).toFixed(2))
        }

        Column {
            visible: EditorState.tts.running
            width: parent.width
            spacing: Theme.spacingMd

            ThemedLabel {
                width: parent.width
                tone: "default"
                elide: Text.ElideRight
                text: EditorState.tts.loading
                      ? qsTr("Loading voice model (first use takes a while)…")
                      : EditorState.tts.status
            }

            ThemedProgressBar {
                width: parent.width
                value: EditorState.tts.progress
                opacity: EditorState.tts.loading ? 0.4 : 1
            }
        }

        Row {
            spacing: Theme.spacingMd
            layoutDirection: Qt.RightToLeft
            width: parent.width

            ThemedButton {
                visible: !EditorState.tts.running
                text: qsTr("Generate")
                variant: "primary"
                glyph: Theme.icons.audioLines
                enabled: EditorState.tts.available
                onClicked: EditorState.tts.voiceoverFromSubtitles(
                               root.trackIndex, root.clipIndex, voiceBox.currentValue,
                               langBox.currentValue, exaggerationSlider.value,
                               { pace: EditorState.tts.lastPace, linePauseMs: EditorState.tts.lastLinePauseMs })
            }

            ThemedButton {
                visible: EditorState.tts.running
                text: qsTr("Cancel")
                variant: "destructive"
                glyph: Theme.icons.x
                onClicked: EditorState.tts.cancel()
            }

            ThemedButton {
                visible: !EditorState.tts.running
                text: qsTr("Close")
                variant: "secondary"
                onClicked: root.close()
            }
        }
    }
}
