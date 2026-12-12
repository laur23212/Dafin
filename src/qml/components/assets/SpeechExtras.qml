import QtQuick
import Drift

// Dafin: every download the speech tools can use, in one place, so nobody has to hunt for them in
// Extras. Each row says what it is for, whether it is installed, its size, and opens it in Extras.
CollapsibleSection {
    id: root

    title: qsTr("Add-ons for speech")
    tooltip: qsTr("Downloads the speech tools can use. Only what you install takes up space.")

    // Rows: {id, name, use, how, installed}. Rows for add-ons this build does not offer are left out.
    readonly property var rows: {
        void Addons.catalog
        void LocalAi.models
        const out = []
        out.push({ id: "tts.chatterbox-multilingual", name: qsTr("Voice model"),
                   use: qsTr("Turns your script into speech and copies a voice from a short recording. Everything in this tab needs it."),
                   how: qsTr("Once installed: type a script, pick a voice, press Preview."),
                   installed: EditorState.tts.available })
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
                AiHint { visible: !modelData.installed; text: modelData.how }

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
