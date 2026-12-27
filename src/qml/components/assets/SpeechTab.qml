import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import QtMultimedia
import Drift
// Speech tab: local text-to-speech with optional voice cloning, placed at the playhead.
Item {
    id: root

    readonly property bool ready: EditorState.tts.available
    property bool runtimeReady: Addons.runtimeAvailable()
    property string resultText: ""
    property bool resultOk: true

    readonly property string clipKind: {
        const data = EditorState.selectedClipData
        return (data && data.kind) ? data.kind : ""
    }
    readonly property bool clipUsable: clipKind === "video" || clipKind === "audio"
    readonly property bool busy: EditorState.tts.running || EditorState.voices.encoding

    function selectVoice(id) {
        voiceBox.currentIndex = Math.max(0, voiceBox.indexOfValue(id))
    }

    // A preset voice's sample clip, when Dafin ships one (Supertonic's voices have no recording).
    function presetSampleUrl(voice) {
        // The clip in the chosen language, else any clip of that voice.
        const samples = EditorState.tts.voiceSamples(enginePicker.engine.id || "").filter(s => s.voice === voice)
        const same = samples.find(s => s.lang === (langBox.currentValue || ""))
        return same ? same.url : (samples.length > 0 ? samples[0].url : "")
    }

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

    Connections {
        target: EditorState.voices
        function onToneAdded(voiceId, tone) {
            root.resultOk = true
            root.resultText = qsTr("Tone sample saved")
        }
        function onVoiceAdded(id) {
            root.selectVoice(id)
            root.resultOk = true
            root.resultText = qsTr("Voice saved")
        }
        function onError(message) {
            root.resultOk = false
            root.resultText = message
        }
    }

    Connections {
        target: Addons
        function onKindChanged(kind) {
            if (kind === "onnxruntime")
                root.runtimeReady = Addons.runtimeAvailable()
        }
    }

    MediaPlayer {
        id: voicePlayer
        audioOutput: AudioOutput {}
    }

    Flickable {
        anchors.fill: parent
        contentWidth: width
        contentHeight: speechColumn.height + Theme.spacing3xl
        clip: true
        ScrollBar.vertical: AppScrollBar { }

        Column {
            id: speechColumn
            x: Theme.pagePadding
            width: parent.width - Theme.pagePadding * 2
            spacing: Theme.spacingLg
            topPadding: Theme.pagePadding

            readonly property real contentWidth: width

            Text {
                width: speechColumn.contentWidth
                wrapMode: Text.WordWrap
                text: root.ready
                      ? qsTr("Turn a script into speech with a built-in or cloned voice. It is generated on this device and added at the playhead.")
                      : qsTr("Speech generation runs on this device and needs the voice model.")
                color: Theme.c.speechTab.foregroundMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
            }

            AiModelDownload {
                visible: !root.ready
                width: speechColumn.contentWidth
                addonIds: ["tts.chatterbox-multilingual"]
                purpose: qsTr("Speech needs a voice model. It is free, runs on this computer and is only downloaded if you use it. For Romanian, choose Supertonic 3 or MOSS-TTS in Add-ons for speech below.")
                buttonText: qsTr("Download voice model")
            }

            Column {
                visible: root.ready
                width: speechColumn.contentWidth
                spacing: Theme.spacingLg

                SpeechScriptEditor {
                    id: scriptEditor
                    width: parent.width
                    editable: !EditorState.tts.running
                    voiceId: voiceBox.currentValue || ""
                    language: langBox.currentValue || ""
                    tonesAvailable: enginePicker.canUseTones
                    toneLimitation: enginePicker.toneLimitation
                    actedTones: enginePicker.engine.actedTones || []
                }

                ThemedLabel {
                    text: qsTr("Voice")
                    tone: "default"
                    size: "sm"
                }

                Row {
                    width: parent.width
                    spacing: Theme.spacingSm

                    ThemedComboBox {
                        id: voiceBox
                        width: parent.width - previewButton.width - moreButton.width - parent.spacing * 2
                        anchors.verticalCenter: parent.verticalCenter
                        enabled: !root.busy
                        // The engine's own voices (Supertonic) or the voice library (Chatterbox, MOSS).
                        model: enginePicker.usesPresets ? enginePicker.presets
                                                        : (enginePicker.mixedVoices ? enginePicker.mixedList
                                                                                    : EditorState.voices)
                        textRole: "name"
                        valueRole: "id"
                        Component.onCompleted: root.selectVoice(EditorState.tts.lastVoice)
                        onModelChanged: root.selectVoice(EditorState.tts.lastVoice)
                    }

                    IconButton {
                        id: previewButton
                        anchors.verticalCenter: parent.verticalCenter
                        readonly property bool playing: voicePlayer.playbackState === MediaPlayer.PlayingState
                        readonly property bool preset: enginePicker.usesPresets
                                                       || enginePicker.isPreset(voiceBox.currentValue)
                        readonly property string presetUrl: preset ? root.presetSampleUrl(voiceBox.currentValue) : ""
                        enabled: !preset || presetUrl.length > 0
                        glyph: playing ? Theme.icons.pause : Theme.icons.play
                        tooltip: playing ? qsTr("Stop")
                                         : (preset ? qsTr("Play an AI-generated sample of this voice")
                                                                     : qsTr("Play the voice sample"))
                        onClicked: {
                            if (playing) {
                                voicePlayer.stop()
                                return
                            }
                            voicePlayer.source = preset
                                                 ? presetUrl : EditorState.voices.referenceUrl(voiceBox.currentValue)
                            voicePlayer.play()
                        }
                    }

                    IconButton {
                        id: moreButton
                        anchors.verticalCenter: parent.verticalCenter
                        glyph: Theme.icons.ellipsis
                        readonly property bool own: voiceBox.currentValue !== undefined
                                                    && !EditorState.voices.isBuiltIn(voiceBox.currentValue)
                        tooltip: qsTr("Tone samples, rename or delete this voice")
                        enabled: voiceBox.currentValue !== undefined && !root.busy && !enginePicker.usesPresets
                                 && !enginePicker.isPreset(voiceBox.currentValue)
                        onClicked: voiceMenu.popup()

                        ThemedContextMenu {
                            id: voiceMenu
                            ThemedMenuItem {
                                text: qsTr("Add a tone sample from the selected clip")
                                enabled: root.clipUsable
                                onTriggered: voiceDialog.openForClip(true)
                            }
                            ThemedMenuItem {
                                text: qsTr("Record a tone sample…")
                                icon.name: Theme.icons.mic
                                onTriggered: voiceDialog.openForMic(true)
                            }
                            ThemedMenuItem {
                                text: qsTr("Import a tone sample…")
                                icon.name: Theme.icons.upload
                                onTriggered: voiceDialog.openForFile(true)
                            }
                            ThemedMenuSeparator { }
                            ThemedMenuItem {
                                text: qsTr("Rename…")
                                icon.name: Theme.icons.pencil
                                enabled: moreButton.own
                                onTriggered: renameDialog.openWith(qsTr("Rename voice"), voiceBox.currentText)
                            }
                            ThemedMenuItem {
                                text: qsTr("Delete")
                                enabled: moreButton.own
                                icon.name: Theme.icons.trash
                                onTriggered: {
                                    voicePlayer.stop()
                                    EditorState.voices.remove(voiceBox.currentValue)
                                    voiceBox.currentIndex = 0
                                }
                            }
                        }
                    }
                }

                ThemedButton {
                    id: newVoiceButton
                    visible: enginePicker.canCopyVoices
                    width: parent.width
                    text: qsTr("New voice")
                    variant: "secondary"
                    glyph: Theme.icons.plus
                    enabled: !root.busy
                    tooltip: qsTr("Clone a voice from a recording")
                    onClicked: newVoiceMenu.popup()

                    ThemedContextMenu {
                        id: newVoiceMenu
                        ThemedMenuItem {
                            text: qsTr("From selected clip")
                            enabled: root.clipUsable
                            onTriggered: voiceDialog.openForClip()
                        }
                        ThemedMenuItem {
                            text: qsTr("Record…")
                            icon.name: Theme.icons.mic
                            onTriggered: voiceDialog.openForMic()
                        }
                        ThemedMenuItem {
                            text: qsTr("Import file…")
                            icon.name: Theme.icons.upload
                            onTriggered: voiceDialog.openForFile()
                        }
                    }
                }

                Text {
                    visible: EditorState.voices.encoding
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: EditorState.tts.loading
                          ? qsTr("Loading voice model (first use takes a while)…")
                          : qsTr("Learning the voice…")
                    color: Theme.c.speechTab.foregroundMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                }

                ThemedLabel {
                    text: qsTr("Language")
                    tone: "default"
                    size: "sm"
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
                    Component.onCompleted: currentIndex = Math.max(0, indexOfValue(EditorState.tts.lastLanguage))
                    onModelChanged: currentIndex = Math.max(0, indexOfValue(EditorState.tts.lastLanguage))
                }

                SpeechEnginePicker {
                    id: enginePicker
                    width: parent.width
                    language: langBox.currentValue || ""
                    editable: !EditorState.tts.running
                }

                AiHint {
                    visible: enginePicker.usesPresets
                    width: parent.width
                    text: qsTr("%1 reads with its own voices and cannot copy one from a recording, so your saved voices are listed for the other engines.")
                          .arg(enginePicker.engine.name || "")
                }

                SpeechDelivery {
                    id: delivery
                    width: parent.width
                    enabled: !EditorState.tts.running
                    showExpressiveness: !enginePicker.engine.id || !!enginePicker.engine.usesExpressiveness
                }

                EngineOptions {
                    width: parent.width
                    enabled: !EditorState.tts.running
                    engine: enginePicker.engine
                    language: langBox.currentValue || ""
                    voiceId: voiceBox.currentValue || ""
                    editor: scriptEditor
                }

                SpeechTakes {
                    width: parent.width
                    script: scriptEditor.text
                    voiceId: voiceBox.currentValue || ""
                    language: langBox.currentValue || ""
                    exaggeration: delivery.exaggeration
                    options: delivery.options
                }

                Text {
                    visible: root.resultText.length > 0
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: root.resultText
                    color: root.resultOk ? Theme.c.speechTab.foregroundMuted : Theme.c.speechTab.destructive
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                }
            }

            // Dafin: for a voice that is already recorded; the same tool as AI › Improve accent.
            CollapsibleSection {
                width: speechColumn.contentWidth
                visible: EditorState.accent.available
                title: qsTr("Improve accent")
                tooltip: qsTr("Change the accent of a voice recording on the timeline, in the same voice.")
                expanded: false

                Loader {
                    width: parent.width
                    active: parent.visible
                    sourceComponent: Component { AccentControls { } }
                }
            }

            SpeechExtras {
                width: speechColumn.contentWidth
                expanded: !root.ready
            }
        }
    }

    NameDialog {
        id: renameDialog
        onSubmitted: name => EditorState.voices.rename(voiceBox.currentValue, name)
    }

    ThemedDialog {
        id: voiceDialog

        property string mode: "clip"
        // A tone sample for the selected voice rather than a new voice.
        property bool toneMode: false
        property string toneVoice: ""
        property string toneVoiceName: ""
        readonly property var toneChoices: {
            void EditorState.voices.toneRevision
            const have = EditorState.voices.tonesOf(toneVoice)
            return EditorState.tts.toneCatalog().map(t => ({
                id: t.id, hint: t.hint,
                label: have.indexOf(t.id) >= 0 ? qsTr("%1 (replace the sample)").arg(t.label) : t.label }))
        }
        readonly property var currentTone: toneChoices[Math.max(0, toneBox.currentIndex)]
        property string sourcePath: ""
        property real sourceIn: 0
        property real sourceOut: 0
        property real offset: 0
        readonly property real range: Math.max(0, sourceOut - sourceIn)
        readonly property bool recording: EditorState.voices.recording
        readonly property bool saveReady: (toneMode || nameField.text.trim().length > 0) && rightsBox.checked
                                         && (mode !== "mic"
                                             || (recording && EditorState.voices.recordingSeconds >= 3))

        title: toneMode ? qsTr("Tone sample for %1").arg(toneVoiceName)
                        : (mode === "mic" ? qsTr("Record a voice")
                                          : (mode === "file" ? qsTr("Import a voice") : qsTr("Voice from clip")))
        preferredWidth: Theme.dialogWidthMd
        acceptText: qsTr("Save")
        showAccept: saveReady

        function openWithName(defaultName, tone) {
            toneMode = !!tone
            toneVoice = voiceBox.currentValue || ""
            toneVoiceName = voiceBox.currentText
            nameField.text = defaultName
            rightsBox.checked = false
            offset = 0
            open()
            nameField.forceActiveFocus()
            nameField.selectAll()
        }

        function openForClip(tone) {
            const data = EditorState.selectedClipData
            mode = "clip"
            sourcePath = data.path
            sourceIn = data.inPoint
            sourceOut = data.outPoint
            openWithName(data.name || qsTr("My voice"), tone)
        }

        function openForMic(tone) {
            mode = "mic"
            openWithName(qsTr("My voice"), tone)
        }

        function openForFile(tone) {
            const url = FileDialogs.openFile(qsTr("Import a voice sample"),
                                             [qsTr("Audio files (*.wav *.mp3 *.flac *.ogg *.m4a *.aac *.opus)"),
                                              qsTr("All files (*)")])
            if (url == "")
                return
            mode = "file"
            sourcePath = url.toString()
            openWithName(decodeURIComponent(sourcePath.split("/").pop().replace(/\.[^.]*$/, "")), tone)
        }

        onAccepted: {
            if (toneMode) {
                const tone = currentTone.id
                if (mode === "mic")
                    EditorState.voices.stopRecordingAndAddTone(toneVoice, tone)
                else if (mode === "file")
                    EditorState.voices.addToneFromFile(toneVoice, tone, sourcePath)
                else
                    EditorState.voices.addToneFromMedia(toneVoice, tone, sourcePath, sourceIn + offset,
                                                        Math.min(sourceOut, sourceIn + offset + 20))
                return
            }
            const name = nameField.text.trim()
            if (mode === "mic")
                EditorState.voices.stopRecordingAndAdd(name)
            else if (mode === "file")
                EditorState.voices.addFromFile(sourcePath, name)
            else
                EditorState.voices.addFromMedia(sourcePath, sourceIn + offset,
                                                Math.min(sourceOut, sourceIn + offset + 20), name)
        }
        onClosed: EditorState.voices.cancelRecording()

        contentItem: Column {
            spacing: Theme.spacingLg
            width: parent ? parent.width : 360

            ThemedLabel {
                visible: !voiceDialog.toneMode
                text: qsTr("Name")
            }

            ThemedTextField {
                id: nameField
                visible: !voiceDialog.toneMode
                width: parent.width
                placeholderText: qsTr("My voice")
            }

            ThemedLabel {
                visible: voiceDialog.toneMode
                text: qsTr("Tone or reading style of this recording")
            }

            ThemedComboBox {
                id: toneBox
                visible: voiceDialog.toneMode
                width: parent.width
                textRole: "label"
                valueRole: "id"
                model: voiceDialog.toneChoices
            }

            ThemedLabel {
                visible: voiceDialog.toneMode
                width: parent.width
                wrapMode: Text.WordWrap
                text: qsTr("Same person as the voice. %1 The copy follows the mood of the recording, so read it the way you want it to sound.")
                      .arg(voiceDialog.currentTone ? voiceDialog.currentTone.hint : "")
            }

            ThemedButton {
                visible: voiceDialog.toneMode && voiceDialog.currentTone !== undefined
                         && EditorState.voices.canRemoveTone(voiceDialog.toneVoice, voiceDialog.currentTone.id)
                text: qsTr("Remove this sample")
                glyph: Theme.icons.trash
                variant: "ghost"
                onClicked: {
                    EditorState.voices.removeTone(voiceDialog.toneVoice, voiceDialog.currentTone.id)
                    voiceDialog.close()
                }
            }

            ThemedLabel {
                visible: voiceDialog.mode === "clip"
                width: parent.width
                text: voiceDialog.range > 20
                      ? qsTr("The clip is longer than 20 seconds, so 20 seconds are used. Starting at %1 s.")
                            .arg(voiceDialog.offset.toFixed(1))
                      : qsTr("Using %1 seconds of the selected clip.").arg(voiceDialog.range.toFixed(1))
            }

            ThemedSlider {
                visible: voiceDialog.mode === "clip" && voiceDialog.range > 20
                width: parent.width
                label: qsTr("Start offset")
                from: 0
                to: Math.max(0.1, voiceDialog.range - 20)
                value: voiceDialog.offset
                valueFormatter: v => qsTr("%1 s").arg(Number(v).toFixed(1))
                onMoved: voiceDialog.offset = value
            }

            Column {
                visible: voiceDialog.mode === "mic"
                width: parent.width
                spacing: Theme.spacingMd

                ThemedLabel {
                    width: parent.width
                    text: voiceDialog.toneMode
                          ? qsTr("Record 5 to 20 seconds in a quiet room, read in the way chosen above. Read anything that suits it, or this:")
                          : qsTr("Record 5 to 20 seconds in a quiet room. Read this aloud in your natural voice:")
                }

                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: qsTr("The quick brown fox jumps over the lazy dog, while a gentle breeze moves through the quiet garden and the evening light fades slowly.")
                    color: Theme.c.speechTab.foreground
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeSm
                }

                Rectangle {
                    width: parent.width
                    height: Theme.spacingMd
                    radius: Theme.c.speechTab.meterRadius
                    color: Theme.c.speechTab.meterBackground

                    Rectangle {
                        width: parent.width * Math.max(0, Math.min(1, EditorState.voices.level))
                        height: parent.height
                        radius: parent.radius
                        color: Theme.c.speechTab.accent
                    }
                }

                Row {
                    spacing: Theme.spacingLg

                    ThemedButton {
                        text: voiceDialog.recording ? qsTr("Recording…") : qsTr("Start recording")
                        variant: "secondary"
                        glyph: Theme.icons.mic
                        enabled: !voiceDialog.recording
                        onClicked: EditorState.voices.startRecording()
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("%1 s").arg(EditorState.voices.recordingSeconds.toFixed(1))
                        color: Theme.c.speechTab.foreground
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeSm
                    }
                }
            }

            ThemedCheckBox {
                id: rightsBox
                width: parent.width
                text: qsTr("I have the right to use this person's voice")
            }
        }
    }
}
