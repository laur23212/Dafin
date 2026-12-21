import QtQuick
import Drift

// Dafin: which voice engine reads the chosen language. Shown when two installed engines speak it
// (Supertonic and MOSS both do Romanian); the choice is remembered per language. Also says when
// more languages (Romanian among them) would come with an engine not installed yet. The panels
// read `engine` to know whether the voice list is the engine's presets or the voice library, and
// whether tone samples apply.
Column {
    id: root

    property string language: ""
    property bool editable: true

    readonly property var choices: {
        void EditorState.tts.engineRevision
        return root.language.length > 0 ? EditorState.tts.enginesFor(root.language) : []
    }
    readonly property var engine: {
        void EditorState.tts.engineRevision
        return root.language.length > 0 ? EditorState.tts.engineFor(root.language) : ({})
    }
    readonly property var presets: root.engine.presets || []
    // The engine reads with its own fixed voices rather than the voice library's.
    readonly property bool usesPresets: root.presets.length > 0 && !root.engine.canCopyVoices
    // Voices of its own and copied ones, in one list.
    readonly property bool mixedVoices: root.presets.length > 0 && !!root.engine.canCopyVoices
    readonly property var mixedList: {
        void EditorState.tts.voiceRevision
        void EditorState.tts.engineRevision
        return root.mixedVoices ? EditorState.tts.voiceChoices(root.language) : []
    }
    function isPreset(voice) {
        return root.presets.some(p => p.id === voice)
    }
    readonly property bool canCopyVoices: !root.engine.id || !!root.engine.canCopyVoices
    readonly property bool canUseTones: !root.engine.id || !!root.engine.canUseToneSamples
    readonly property string toneLimitation: root.engine.toneLimitation || ""
    readonly property bool moreLanguages: {
        void EditorState.tts.engineRevision
        return EditorState.tts.moreLanguagesAvailable()
    }

    function sync() {
        engineBox.currentIndex = Math.max(0, engineBox.indexOfValue(root.engine.id || ""))
    }

    onEngineChanged: sync()
    onChoicesChanged: sync()

    spacing: Theme.spacingXs
    visible: root.choices.length > 1 || root.moreLanguages

    ThemedLabel {
        visible: root.choices.length > 1
        text: qsTr("Voice engine")
        tone: "default"
        size: "sm"
    }

    ThemedComboBox {
        id: engineBox
        visible: root.choices.length > 1
        width: parent.width
        enabled: root.editable
        model: root.choices
        textRole: "name"
        valueRole: "id"
        Component.onCompleted: root.sync()
        onActivated: EditorState.tts.setEngineFor(root.language, currentValue)
    }

    AiHint {
        visible: root.choices.length > 1 && (root.engine.blurb || "").length > 0
        width: parent.width
        text: root.engine.blurb || ""
    }

    AiHint {
        visible: root.moreLanguages
        width: parent.width
        text: qsTr("Romanian and other languages come with Supertonic 3 or MOSS-TTS: see Add-ons for speech below, where you can also listen to them first.")
    }
}
