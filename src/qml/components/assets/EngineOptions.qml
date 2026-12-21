pragma ComponentBehavior: Bound
import QtQuick
import Drift

// Dafin: the chosen voice engine's own settings, and the marks it reads in a script, shared by the
// Speech tab and AI › Text to speech. The engine says which settings it has (TtsEngine::options);
// TtsController remembers them, so voice-overs and the assistant use them too.
Column {
    id: root

    property string language: ""
    property string voiceId: ""
    property var engine: ({})
    // The SpeechScriptEditor the mark buttons write into.
    property var editor: null
    property bool open: false
    property bool writing: false
    property int reload: 0

    // Rebuilt for another engine, language or voice, not for this panel's own changes: a slider
    // being dragged must not be replaced under the pointer.
    readonly property var rows: {
        void root.reload
        void root.engine.id
        void EditorState.tts.engineRevision
        return root.language.length > 0 ? EditorState.tts.engineOptions(root.language, root.voiceId) : []
    }
    readonly property var tags: root.engine.scriptTags || []

    function write(id, value) {
        root.writing = true
        EditorState.tts.setEngineOption(root.language, id, value, root.voiceId)
        root.writing = false
    }

    Connections {
        target: EditorState.tts
        function onOptionsChanged() {
            if (!root.writing)
                root.reload += 1
        }
    }

    spacing: Theme.spacingSm
    visible: root.rows.length > 0 || root.tags.length > 0

    ThemedLabel {
        visible: root.tags.length > 0
        text: qsTr("Add to the script")
        size: "sm"
    }

    Flow {
        width: root.width
        spacing: Theme.spacingSm
        visible: root.tags.length > 0

        Repeater {
            model: root.tags

            ThemedChip {
                required property var modelData
                text: modelData.label
                onClicked: {
                    if (root.editor)
                        root.editor.insertMark(modelData.text)
                }
            }
        }
    }

    ThemedChip {
        visible: root.rows.length > 0
        text: qsTr("%1 options").arg(root.engine.name || qsTr("Voice"))
        selected: root.open
        onClicked: root.open = !root.open
    }

    Column {
        width: root.width
        spacing: Theme.spacingMd
        visible: root.open

        Repeater {
            model: root.open ? root.rows : []

            Column {
                id: row
                required property var modelData

                readonly property string type: modelData.type
                // A wide whole-number range (a seed, a token limit) is typed, not slid.
                readonly property bool typed: type === "int" && modelData.max - modelData.min > 500
                readonly property bool slid: type === "number" || (type === "int" && !typed)

                width: root.width
                spacing: Theme.spacingXs

                ThemedLabel {
                    visible: row.type !== "toggle"
                    text: row.slid ? qsTr("%1: %2").arg(row.modelData.label)
                                         .arg(row.type === "int" ? Math.round(slider.value) : slider.value.toFixed(2))
                                   : row.modelData.label
                    size: "sm"
                }

                ThemedSlider {
                    id: slider
                    visible: row.slid
                    width: row.width
                    label: row.modelData.label
                    from: row.slid ? row.modelData.min : 0
                    to: row.slid ? row.modelData.max : 1
                    stepSize: row.slid ? row.modelData.step : 0
                    value: row.slid ? row.modelData.value : 0
                    valueFormatter: v => row.type === "int" ? String(Math.round(v)) : v.toFixed(2)
                    onMoved: root.write(row.modelData.id, value)
                }

                ThemedTextField {
                    visible: row.typed
                    width: row.width
                    text: row.typed ? String(row.modelData.value) : ""
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator {
                        bottom: row.typed ? row.modelData.min : 0
                        top: row.typed ? row.modelData.max : 0
                    }
                    onTextEdited: {
                        if (acceptableInput)
                            root.write(row.modelData.id, Number(text))
                    }
                }

                ThemedSwitch {
                    visible: row.type === "toggle"
                    text: row.modelData.label
                    checked: row.type === "toggle" && row.modelData.value === true
                    onToggled: root.write(row.modelData.id, checked)
                }

                ThemedComboBox {
                    visible: row.type === "choice"
                    width: row.width
                    model: row.modelData.choices
                    textRole: "label"
                    valueRole: "value"
                    Component.onCompleted: currentIndex = Math.max(0, indexOfValue(row.modelData.value))
                    onActivated: root.write(row.modelData.id, currentValue)
                }

                ThemedTextArea {
                    visible: row.type === "text"
                    width: row.width
                    height: 56
                    text: row.type === "text" ? row.modelData.value : ""
                    onTextChanged: {
                        if (row.type === "text" && activeFocus)
                            root.write(row.modelData.id, text)
                    }
                }

                AiHint {
                    visible: (row.modelData.hint || "").length > 0
                    width: row.width
                    text: row.modelData.hint || ""
                }
            }
        }

        ThemedChip {
            text: qsTr("Back to defaults")
            onClicked: EditorState.tts.resetEngineOptions(root.language, root.voiceId)
        }
    }
}
