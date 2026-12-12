import QtQuick
import QtMultimedia
import Drift

// Dafin: play buttons for a voice engine's sample clips (speech-samples/), so a voice can be heard
// before its download. Every clip is AI-generated and says so. Hidden when the engine has none.
Column {
    id: root

    property string engineId: ""
    readonly property var allSamples: root.engineId.length > 0 ? EditorState.tts.voiceSamples(root.engineId) : []
    // One language at a time (every voice has a Romanian and an English clip).
    readonly property var languages: {
        const out = []
        for (const s of root.allSamples) {
            if (!out.some(l => l.code === s.lang))
                out.push({ code: s.lang, name: s.languageName, text: s.text })
        }
        return out
    }
    property string language: ""
    readonly property var current: root.languages.find(l => l.code === root.language) || root.languages[0] || null
    readonly property var samples: root.current ? root.allSamples.filter(s => s.lang === root.current.code) : []
    property string playing: ""

    function toggle(url) {
        if (root.playing === url) {
            player.stop()
            return
        }
        player.stop()
        player.source = url
        player.play()
        root.playing = url
    }

    visible: root.allSamples.length > 0
    spacing: Theme.spacingXs

    MediaPlayer {
        id: player
        audioOutput: AudioOutput {}
        onPlaybackStateChanged: {
            if (playbackState === MediaPlayer.StoppedState)
                root.playing = ""
        }
    }

    ThemedLabel {
        width: parent.width
        wrapMode: Text.WordWrap
        size: "sm"
        tone: "muted"
        text: root.current
              ? qsTr("Listen before downloading (AI-generated samples, %1): “%2”").arg(root.current.name).arg(root.current.text)
              : ""
    }

    Flow {
        visible: root.languages.length > 1
        width: parent.width
        spacing: Theme.spacingXs

        Repeater {
            model: root.languages

            ThemedButton {
                required property var modelData
                variant: root.current && root.current.code === modelData.code ? "secondary" : "ghost"
                text: modelData.name
                onClicked: {
                    player.stop()
                    root.language = modelData.code
                }
            }
        }
    }

    Flow {
        width: parent.width
        spacing: Theme.spacingSm

        Repeater {
            model: root.samples

            Row {
                required property var modelData
                spacing: Theme.spacingXs

                ThemedButton {
                    variant: "ghost"
                    glyph: root.playing === modelData.url ? Theme.icons.pause : Theme.icons.play
                    text: modelData.name
                    tooltip: root.playing === modelData.url ? qsTr("Stop") : qsTr("Play this AI-generated sample")
                    onClicked: root.toggle(modelData.url)
                }

                // For a copied voice: the recording it was copied from, to compare.
                ThemedButton {
                    visible: (modelData.referenceUrl || "").length > 0
                    variant: "ghost"
                    glyph: root.playing === modelData.referenceUrl ? Theme.icons.pause : Theme.icons.play
                    text: qsTr("Original recording")
                    tooltip: qsTr("The real recording the voice was copied from")
                    onClicked: root.toggle(modelData.referenceUrl)
                }
            }
        }
    }
}
