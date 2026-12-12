import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: AI › Text to speech. Chatterbox on this computer (EditorState.tts, voices from
// EditorState.voices): type, pick a voice and a style, preview takes, then Insert puts the chosen
// one at the playhead on the first audio track with room (one undo step). Cloning a voice stays in
// the Speech tab of the media panel.
AiToolPage {
    id: root

    description: qsTr("Type a script and turn it into a natural voice-over. Runs on this computer.")

    readonly property bool ready: EditorState.tts.available
    readonly property bool busy: EditorState.tts.running || EditorState.voices.encoding
    readonly property bool hasText: EditorState.tts.plainText(scriptField.text).trim().length > 0

    Component.onCompleted: {
        if (root.ready)
            EditorState.tts.warmUp()
    }

    Connections {
        target: EditorState.tts
        function onAvailableChanged() {
            if (EditorState.tts.available)
                EditorState.tts.warmUp()
        }
    }

    AiModelDownload {
        width: root.contentWidth
        visible: !root.ready
        addonIds: ["tts.chatterbox-multilingual"]
        purpose: qsTr("Text to speech needs the voice model. It is free, runs on this computer and is only downloaded if you use it.")
        buttonText: qsTr("Download voice model")
    }

    Column {
        width: root.contentWidth
        spacing: Theme.spacingSm
        visible: root.ready

        SpeechScriptEditor {
            id: scriptField
            width: root.contentWidth
            areaHeight: 120
            editable: !EditorState.tts.running
            voiceId: voiceBox.currentValue || ""
            language: langBox.currentValue || ""
        }

        Text {
            text: qsTr("Voice")
            color: Theme.c.subtitlesTab.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }

        ThemedComboBox {
            id: voiceBox
            width: root.contentWidth
            enabled: !root.busy
            model: EditorState.voices
            textRole: "name"
            valueRole: "id"
            Component.onCompleted: {
                const row = EditorState.voices.indexOfId(EditorState.tts.lastVoice)
                currentIndex = row >= 0 ? row : 0
            }
        }

        Text {
            text: qsTr("Language")
            color: Theme.c.subtitlesTab.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }

        ThemedComboBox {
            id: langBox
            width: root.contentWidth
            enabled: !EditorState.tts.running
            textRole: "label"
            valueRole: "code"
            model: EditorState.tts.languageOptions()
            Component.onCompleted: currentIndex = Math.max(0, indexOfValue(EditorState.tts.lastLanguage))
        }

        AiHint {
            text: qsTr("New voices and tone samples are made in the Speech tab of the media panel.")
        }

        SpeechDelivery {
            id: delivery
            width: root.contentWidth
            enabled: !EditorState.tts.running
        }

        SpeechTakes {
            width: root.contentWidth
            script: scriptField.text
            voiceId: voiceBox.currentValue || ""
            language: langBox.currentValue || ""
            exaggeration: delivery.exaggeration
            options: delivery.options
        }
    }

    AiHint {
        visible: root.ready && !root.hasText && !EditorState.tts.running
        text: qsTr("Type a script to preview or insert it.")
    }

    SpeechExtras {
        width: root.contentWidth
        expanded: false
    }
}
