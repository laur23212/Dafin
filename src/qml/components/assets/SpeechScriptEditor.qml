import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: the speech script with its colouring bar. Select words, then press a reading style
// (tints the background) or a tone (colours the words); "Suggest with AI" lets the built-in AI mark
// what is left uncoloured, faded until kept. Marks are written into the text as small tags
// ([furious]…[/furious]), so undo, copy and paste keep them. Each marked part is spoken from the
// voice's sample for that tone or style; one with no sample is read plainly and the line below says so.
Column {
    id: root

    property alias text: area.text
    property string voiceId: ""
    property string language: ""
    property bool editable: true
    property real areaHeight: 140
    // Dafin: false when the engine reading this language cannot use tone samples (Supertonic): the
    // colouring bar is greyed out and `toneLimitation` says why. Marks already in the text stay.
    property bool tonesAvailable: true
    property string toneLimitation: ""
    // Tones the engine performs without a sample of the voice.
    property var actedTones: []

    readonly property var catalog: EditorState.tts.toneCatalog()
    readonly property var styles: catalog.filter(t => t.style)
    readonly property var tones: catalog.filter(t => !t.style)
    // Which samples the voice has; re-read when one is added or removed.
    readonly property var have: {
        void EditorState.voices.toneRevision
        return EditorState.voices.tonesOf(root.voiceId)
    }
    readonly property string plain: EditorState.tts.plainText(area.text)
    readonly property var missing: {
        void EditorState.voices.toneRevision
        const acted = root.catalog.filter(t => root.actedTones.indexOf(t.id) >= 0).map(t => t.label)
        return root.tonesAvailable
               ? EditorState.tts.missingTones(area.text, root.voiceId).filter(l => acted.indexOf(l) < 0) : []
    }
    readonly property bool suggested: area.text.indexOf("[~") >= 0 && EditorState.tts.hasSuggestions(area.text)

    // The one note shown under the bar: {text, warning, button, glyph, action}.
    property var note: null

    function mark(id) {
        const start = area.selectionStart
        const end = area.selectionEnd
        if (start === end) {
            note = { text: qsTr("Select the words to colour first."), warning: false }
            return
        }
        const inner = area.getText(start, end)
        const wrapped = "[" + id + "]" + inner + "[/" + id + "]"
        area.remove(start, end)
        area.insert(start, wrapped)
        area.select(start, start + wrapped.length)
        const entry = catalog.find(t => t.id === id)
        if (have.indexOf(id) < 0 && actedTones.indexOf(id) < 0)
            note = { text: qsTr("%1 is marked, but this voice has no %1 sample yet, so it would be read plainly. Add one: the … button next to the voice › Add a tone sample.").arg(entry.label),
                     warning: true }
        else
            note = null
    }

    // An engine's own mark (a laugh, a breath) at the cursor. A "word" in it stands for the
    // selected words.
    function insertMark(text) {
        const start = area.selectionStart
        const end = area.selectionEnd
        if (start !== end && text.indexOf("word") >= 0) {
            const wrapped = text.replace("word", area.getText(start, end))
            area.remove(start, end)
            area.insert(start, wrapped)
            return
        }
        const before = area.cursorPosition > 0 ? area.getText(area.cursorPosition - 1, area.cursorPosition) : ""
        area.insert(area.cursorPosition, (before && !/\s/.test(before) ? " " : "") + text + " ")
    }

    function clearMarks() {
        const ids = catalog.map(t => t.id).concat(["stress"])
        const strip = s => s.replace(/\[\/?~?([a-z]+)\]/g, (m, id) => ids.indexOf(id) >= 0 ? "" : m)
        const start = area.selectionStart
        const end = area.selectionEnd
        if (start === end) {
            area.text = strip(area.text)
            return
        }
        const inner = strip(area.getText(start, end))
        area.remove(start, end)
        area.insert(start, inner)
        area.select(start, start + inner.length)
    }

    function suggest() {
        if (!LocalAi.available) {
            note = { text: qsTr("The AI can choose tones for the parts you leave uncoloured. It needs Dafin's built-in AI (Qwen): free, runs on this computer, no account. Install it in Extras, then press Suggest again."),
                     warning: false, button: qsTr("Get the built-in AI"), glyph: Theme.icons.puzzle,
                     action: "qwen" }
            return
        }
        if (have.length === 0) {
            note = { text: qsTr("The AI can only pick tones this voice has samples for, and it has none yet. Add one: the … button next to the voice › Add a tone sample."),
                     warning: true }
            return
        }
        note = null
        EditorState.tts.suggestTones(area.text, root.voiceId, root.language)
    }

    spacing: Theme.spacingSm

    Connections {
        target: EditorState.tts
        function onToneSuggestion(script, changed) {
            area.text = script
            root.note = { text: qsTr("The AI's suggestions are faded. Keep them, change them, or discard them."), warning: false }
        }
        function onSuggestionFailed(message) {
            root.note = { text: message, warning: true }
        }
    }

    ThemedTextArea {
        id: area
        width: root.width
        height: root.areaHeight
        enabled: root.editable
        // Dafin: pressing a chip or a button moves the focus off the text, and a Qt text area drops
        // its selection when it loses focus unless this is on; mark() and clearMarks() would then
        // read an empty selection and colour nothing.
        persistentSelection: true
        placeholderText: qsTr("Type what the voice should say")
        placeholderTextColor: Theme.c.speechTab.foregroundMuted

        SpeechScriptHighlighter {
            document: area.textDocument
            tagColor: Theme.c.speechTab.foregroundMuted
            lightBackground: !Theme.darkMode
        }
    }

    AiHint {
        readonly property int seconds: Math.ceil(root.plain.length / 14)
        warning: seconds > 30
        text: seconds > 30
              ? qsTr("About %1 s. Speech longer than 30 seconds often ends in gibberish; split the script into shorter parts.").arg(seconds)
              : qsTr("%1 characters, about %2 s").arg(root.plain.length).arg(seconds)
    }

    component ToneChip: AbstractButton {
        id: chip
        required property var tone
        readonly property bool available: root.have.indexOf(tone.id) >= 0
                                          || root.actedTones.indexOf(tone.id) >= 0

        hoverEnabled: true
        // Dafin: a click must not take the focus from the script (the caret stays where it was);
        // Tab still reaches the chips.
        focusPolicy: Qt.TabFocus
        enabled: root.editable && root.tonesAvailable
        implicitHeight: Theme.controlHeightSm
        implicitWidth: chipRow.implicitWidth + Theme.spacingMd * 2
        opacity: enabled ? (available ? 1 : 0.55) : 0.4
        Accessible.name: tone.label
        Accessible.description: tone.style ? qsTr("Reading style") : qsTr("Tone")

        background: Rectangle {
            radius: height / 2
            color: chip.hovered ? Theme.c.speechTab.meterBackground : "transparent"
            border.width: 1
            border.color: chip.tone.color
        }
        contentItem: Row {
            id: chipRow
            spacing: Theme.spacingSm
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.spacingMd
                height: Theme.spacingMd
                radius: chip.tone.style ? 2 : width / 2
                color: chip.tone.color
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: chip.tone.label
                color: Theme.c.speechTab.foreground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
            }
        }
        ThemedToolTip {
            visible: chip.hovered
            text: (chip.available ? "" : qsTr("No sample for this voice yet. ")) + chip.tone.hint
        }
        onClicked: root.mark(tone.id)
    }

    AiHint {
        visible: root.tonesAvailable
        text: qsTr("Select words, then pick how to read them. A style tints the background, a tone colours the words; faded ones have no sample for this voice yet.")
    }

    AiHint {
        visible: !root.tonesAvailable && root.toneLimitation.length > 0
        warning: true
        text: root.toneLimitation
    }

    Flow {
        width: root.width
        spacing: Theme.spacingSm
        Repeater {
            model: root.styles
            ToneChip { required property var modelData; tone: modelData }
        }
    }

    Flow {
        width: root.width
        spacing: Theme.spacingSm
        Repeater {
            model: root.tones
            ToneChip { required property var modelData; tone: modelData }
        }
    }

    Flow {
        width: root.width
        spacing: Theme.spacingSm

        ThemedButton {
            text: qsTr("Clear marks")
            glyph: Theme.icons.x
            variant: "ghost"
            enabled: root.editable && area.text.length > 0
            tooltip: qsTr("Removes the colours from the selected words, or from the whole script when nothing is selected")
            onClicked: root.clearMarks()
        }

        ThemedButton {
            visible: !EditorState.tts.suggesting
            text: qsTr("Suggest with AI")
            glyph: Theme.icons.sparkles
            variant: "secondary"
            enabled: root.editable && root.tonesAvailable && root.plain.trim().length > 0
            tooltip: qsTr("The built-in AI picks tones for what you left uncoloured. Your own colours stay.")
            onClicked: root.suggest()
        }

        ThemedButton {
            visible: EditorState.tts.suggesting
            text: qsTr("Stop suggesting")
            glyph: Theme.icons.x
            variant: "secondary"
            onClicked: EditorState.tts.cancelSuggestion()
        }

        ThemedButton {
            visible: root.suggested
            text: qsTr("Keep suggestions")
            glyph: Theme.icons.check
            variant: "secondary"
            onClicked: {
                area.text = EditorState.tts.keepSuggestions(area.text)
                root.note = null
            }
        }

        ThemedButton {
            visible: root.suggested
            text: qsTr("Discard suggestions")
            glyph: Theme.icons.trash
            variant: "ghost"
            onClicked: {
                area.text = EditorState.tts.dropSuggestions(area.text)
                root.note = null
            }
        }
    }

    AiHint {
        visible: EditorState.tts.suggesting
        text: qsTr("The built-in AI is reading the script… (the first time it also has to start, which can take a minute)")
    }

    AiHint {
        visible: root.missing.length > 0
        warning: true
        text: qsTr("Read plainly, no sample for this voice: %1. Add samples with the … button next to the voice.")
              .arg(root.missing.join(", "))
    }

    SpeechNotice {
        visible: root.note !== null
        text: root.note ? root.note.text : ""
        warning: root.note ? !!root.note.warning : false
        buttonText: root.note && root.note.button ? root.note.button : ""
        buttonGlyph: root.note && root.note.glyph ? root.note.glyph : Theme.icons.puzzle
        onDismissed: root.note = null
        onButtonClicked: {
            if (root.note && root.note.action === "qwen")
                ShellBridge.main.openExtrasTarget("addon:" + (LocalAi.recommendedId || "llm.qwen35-4b"))
            root.note = null
        }
    }
}
