import QtQuick
import QtMultimedia
import Drift

// Dafin: play buttons for a voice engine's sample clips (speech-samples/), so a voice can be heard
// before its download. Every clip is AI-generated and says so. Hidden when the engine has none.
Column {
    id: root

    property string engineId: ""
    readonly property var samples: root.engineId.length > 0 ? EditorState.tts.voiceSamples(root.engineId) : []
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

    visible: root.samples.length > 0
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
        text: root.samples.length > 0
              ? qsTr("Listen before downloading (AI-generated samples, %1): “%2”")
                    .arg(root.samples[0].languageName).arg(root.samples[0].text)
              : ""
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
