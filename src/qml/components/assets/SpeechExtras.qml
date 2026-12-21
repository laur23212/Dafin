import QtQuick
import Drift

// Dafin: every download the speech tools can use, in one place, so nobody has to hunt for them in
// Extras. Each row says what it is for, whether it is installed, its size, and opens it in Extras.
CollapsibleSection {
    id: root

    title: qsTr("Add-ons for speech")
    tooltip: qsTr("Downloads the speech tools can use. Only what you install takes up space.")

    // Rows: {id, name, use, how, installed, samples?, tryUrl?, terms?}. Rows for add-ons this build
    // does not offer (MOSS on macOS) are left out.
    readonly property var rows: {
        void Addons.catalog
        void LocalAi.models
        const out = []
        void EditorState.tts.engineRevision
        const engines = EditorState.tts.engines()
        const installed = id => engines.some(e => e.id === id && e.installed)
        out.push({ id: "tts.chatterbox-multilingual", name: qsTr("Voice model (Chatterbox)"),
                   use: qsTr("Turns your script into speech and copies a voice from a short recording, with tone samples. 23 languages; not Romanian."),
                   how: qsTr("Once installed: type a script, pick a voice, press Preview."),
                   installed: installed("chatterbox") })
        const supertonic = Addons.entry("dafin.tts.supertonic3")
        if (supertonic.id !== undefined)
            out.push({ id: "dafin.tts.supertonic3", name: qsTr("Romanian voices: Supertonic 3"),
                       use: qsTr("31 languages including Romanian, ten ready-made voices, fast on any processor. It cannot copy a voice or use tone samples, and it has no letter ă: it reads ă as a."),
                       how: qsTr("Once installed: choose Romanian; if MOSS is installed too, pick Supertonic under Voice engine."),
                       terms: qsTr("Its licence (OpenRAIL-M) forbids some uses: anything you publish with it must say clearly that it was made by AI, and it must not imitate a real person without consent."),
                       installed: installed("supertonic"), samples: "supertonic",
                       tryUrl: "https://huggingface.co/spaces/Supertone/supertonic-3" })
        const moss = Addons.entry("dafin.tts.moss15.local")
        if (moss.id !== undefined)
            out.push({ id: "dafin.tts.moss15.local", name: qsTr("Romanian voices: MOSS-TTS v1.5"),
                       use: qsTr("31 languages including Romanian, read with your own voices and tone samples; says ă properly. Large: 9.1 GB plus its 17 MB engine, and it needs a graphics card with at least 6 GB (under 12 GB, part runs on the processor, more slowly)."),
                       how: qsTr("Once installed: choose Romanian and a voice; if Supertonic is installed too, pick MOSS under Voice engine."),
                       installed: installed("moss"), samples: "moss",
                       tryUrl: "https://huggingface.co/spaces/OpenMOSS-Team/MOSS-TTS-v1.5" })
        const small = [
            { id: "dafin.tts.kitten-mini", engine: "kittenmini", name: qsTr("Kitten TTS Mini"),
              use: qsTr("English, eight ready-made voices. About 300 MB, runs on any computer. It cannot copy a voice.") },
            { id: "dafin.tts.kitten2-mini", engine: "kittenmini2", name: qsTr("Kitten TTS2 Mini"),
              use: qsTr("15 languages with ready-made voices, runs on any computer. It cannot copy a voice; no Romanian.") },
            { id: "dafin.tts.kitten2", engine: "kitten2", name: qsTr("Kitten-TTS 2"),
              use: qsTr("Over 100 voices in 16 languages, voice copying, emotions and laughs. About 3.3 GB; best with a graphics card. No Romanian."),
              terms: qsTr("Its licence is free only below USD 1,000,000 of yearly revenue or funding.") },
            { id: "dafin.tts.audio8", engine: "audio8", name: qsTr("Audio8-TTS"),
              use: qsTr("Copies a voice or speaks in its own, 23 languages. About 1.4 GB. No Romanian.") }
        ]
        for (const m of small) {
            if (Addons.entry(m.id).id !== undefined)
                out.push({ id: m.id, name: m.name, use: m.use, terms: m.terms,
                           how: qsTr("Once installed: choose a language, then pick it under Voice engine."),
                           installed: installed(m.engine) })
        }
        const pack = Addons.entry("tts.voices.dafin")
        if (pack.id !== undefined)
            out.push({ id: "tts.voices.dafin", name: qsTr("More voices"),
                       use: qsTr("Ready-made voices, with samples for tones and reading styles."),
                       how: qsTr("Once installed: they appear in the Voice list."),
                       installed: pack.state === "installed" })
        const qwen = LocalAi.recommendedId || "llm.qwen35-4b"
        out.push({ id: qwen, name: qsTr("Built-in AI (Qwen)"),
                   use: qsTr("Suggests tones and reading styles for the parts of a script you leave uncoloured. Also powers AI Assist on this computer."),
                   how: qsTr("Once installed: press Suggest with AI under the script."),
                   installed: LocalAi.available })
        return out
    }

    function sizeText(id) {
        const bytes = Addons.entry(id).downloadSize || 0
        if (bytes <= 0)
            return ""
        return bytes >= 1e9 ? qsTr("%1 GB").arg((bytes / 1e9).toFixed(1)) : qsTr("%1 MB").arg(Math.round(bytes / 1e6))
    }

    Column {
        width: parent.width
        spacing: Theme.spacingLg

        AiHint {
            text: qsTr("Install only what you will use. All of these are free, run on this computer and need no account. Remove them any time in Settings › AI & Cloud › Downloaded AI models.")
        }

        Repeater {
            model: root.rows

            Column {
                required property var modelData
                width: parent.width
                spacing: Theme.spacingXs

                Row {
                    width: parent.width
                    spacing: Theme.spacingSm

                    ThemedLabel {
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.name
                        size: "sm"
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        readonly property string size: root.sizeText(modelData.id)
                        text: modelData.installed ? qsTr("Installed")
                                                  : (size.length > 0 ? qsTr("Not installed · %1").arg(size) : qsTr("Not installed"))
                        color: modelData.installed ? Theme.c.speechTab.accent : Theme.c.speechTab.foregroundMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeXs
                    }
                }

                AiHint { text: modelData.use }
                AiHint { visible: !!modelData.terms; text: modelData.terms || ""; warning: true }
                AiHint { visible: !modelData.installed; text: modelData.how }

                SpeechSamplePlayer {
                    visible: !modelData.installed && allSamples.length > 0
                    width: parent.width
                    engineId: modelData.samples || ""
                }

                ThemedButton {
                    visible: !modelData.installed && !!modelData.tryUrl
                    text: qsTr("Try it online first")
                    glyph: Theme.icons.externalLink
                    variant: "ghost"
                    tooltip: qsTr("Opens the makers' own demo on Hugging Face in your browser")
                    onClicked: Qt.openUrlExternally(modelData.tryUrl)
                }

                ThemedButton {
                    text: modelData.installed ? qsTr("View in Extras") : qsTr("Get it in Extras")
                    glyph: modelData.installed ? Theme.icons.externalLink : Theme.icons.download
                    variant: modelData.installed ? "ghost" : "secondary"
                    tooltip: qsTr("Opens Extras at this add-on")
                    onClicked: ShellBridge.main.openExtrasTarget("addon:" + modelData.id)
                }
            }
        }
    }
}
