import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: Audio › AI music. Songs and instrumentals made on this computer by ACE-Step 1.5, HeartMuLa or
// YuE2 (AiMusic, AiMusicController.cpp; the models run on audio.cpp, no Python). Each model is an
// optional download: its card has one button that fetches and sets up the model and, the first
// time, the engine for this computer. Once one is installed, "Make a song" takes a style, optional
// lyrics and a length; the song lands in Media (or on the timeline at the playhead) with the model,
// licence, style, lyrics and seed recorded on it. What to check before publishing an AI song is
// always at the top (AiMusicDisclaimer); YuE2's non-commercial licence is accepted before it
// downloads and shown again whenever it is the model picked.
AiToolPage {
    id: root

    description: qsTr("Make songs and instrumentals for your videos on this computer: free, offline, no account. Pick a model, describe the music, and add lyrics if you want vocals.")

    readonly property var blurbs: ({
        "dafin.music.acestep15": qsTr("Fast songs with vocals, or instrumentals, in 50+ languages. The lightest of the three: about a minute for a song on a graphics card with 8 GB. The best start."),
        "dafin.music.heartmula": qsTr("Follows your lyrics most closely. Always needs lyrics. English, Chinese, Japanese, Korean and Spanish. Wants a graphics card with about 10 GB."),
        "dafin.music.yue2": qsTr("The most polished songs: it writes the melody and chords before the audio, so it takes longer. Always needs lyrics; the song is as long as they are. For non-commercial projects only.")
    })
    readonly property var tryUrls: ({
        "dafin.music.acestep15": "https://huggingface.co/spaces/ACE-Music/Ace-Step-v1.5",
        "dafin.music.heartmula": "https://huggingface.co/spaces/HeartMuLa/heartmula",
        "dafin.music.yue2": "https://huggingface.co/spaces/mrfakename/yue2-3b"
    })
    readonly property var styleExamples: [
        { label: qsTr("Lo-fi hip hop"), text: "lo-fi hip hop, mellow rhodes piano, vinyl crackle, soft drums, relaxed" },
        { label: qsTr("Upbeat pop"), text: "upbeat pop, bright synths, punchy drums, catchy female vocal, 120 bpm" },
        { label: qsTr("Cinematic"), text: "cinematic orchestral, strings, big drums, epic and emotional build" },
        { label: qsTr("Acoustic folk"), text: "acoustic folk, fingerpicked guitar, warm male vocal, gentle" },
        { label: qsTr("Synthwave"), text: "synthwave, retro 80s synths, driving bass, neon night drive" },
        { label: qsTr("Chill house"), text: "chill house, deep bass, airy pads, four on the floor, summer" },
        { label: qsTr("Rock anthem"), text: "rock anthem, distorted guitars, powerful drums, big chorus" },
        { label: qsTr("Corporate"), text: "light corporate background, ukulele, claps, positive, unobtrusive" }
    ]

    readonly property var installedModels: (AiMusic.models || []).filter(m => m.installed)
    readonly property bool anyInstalled: root.installedModels.length > 0
    property string modelId: LayoutMemory.layoutString("aiMusic/model", "")
    readonly property var current: {
        const list = root.installedModels
        const found = list.find(m => m.id === root.modelId)
        return found || (list.length > 0 ? list[0] : null)
    }
    readonly property bool canInstrumental: !!root.current && !!root.current.instrumental
    readonly property bool instrumental: root.canInstrumental && instrumentalBox.checked
    property string resultText: ""
    property bool resultOk: true

    function addStyle(text) {
        const now = styleArea.text.trim()
        styleArea.text = now.length === 0 ? text : now + ", " + text
    }
    function clock(seconds) {
        const s = Math.round(seconds)
        return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0")
    }
    function make(place) {
        if (!root.current)
            return
        root.resultText = ""
        const reuse = reuseSeed.visible && reuseSeed.checked
        AiMusic.generate(root.current.id, styleArea.text, root.instrumental ? "" : lyricsArea.text,
                         Math.round(lengthSlider.value), root.instrumental,
                         reuse ? Number(AiMusic.lastSong.seed) : -1, place)
    }

    Connections {
        target: AiMusic
        function onFinished(ok, message) {
            root.resultOk = ok
            root.resultText = message
        }
    }

    AiMusicDisclaimer {
        width: root.contentWidth
        nonCommercial: !!root.current && !root.current.commercialUse
    }

    // ---- Make a song ---------------------------------------------------------------------------
    Column {
        width: root.contentWidth
        spacing: Theme.spacingSm
        visible: root.anyInstalled

        ThemedLabel {
            text: qsTr("Make a song")
            size: "sm"
            tone: "default"
        }

        ThemedComboBox {
            id: modelBox
            width: parent.width
            visible: root.installedModels.length > 1
            enabled: !AiMusic.running
            model: root.installedModels
            textRole: "name"
            valueRole: "id"
            currentIndex: Math.max(0, root.installedModels.findIndex(m => root.current && m.id === root.current.id))
            onActivated: {
                root.modelId = currentValue
                LayoutMemory.setLayoutString("aiMusic/model", currentValue)
            }
        }

        AiHint {
            visible: !!root.current
            text: root.current ? root.current.placementText : ""
            warning: !!root.current && root.current.placement === "too-big"
        }

        ThemedLabel { text: qsTr("Style: genre, mood, instruments, voice, tempo") }

        ThemedTextArea {
            id: styleArea
            width: parent.width
            height: 64
            enabled: !AiMusic.running
            wrapMode: TextEdit.Wrap
            placeholderText: qsTr("e.g. upbeat synth pop, female vocal, bright drums, 110 bpm")
            text: LayoutMemory.layoutString("aiMusic/style", "")
            onTextChanged: LayoutMemory.setLayoutString("aiMusic/style", text)
        }

        Flow {
            width: parent.width
            spacing: Theme.spacingXs
            Repeater {
                model: root.styleExamples
                ThemedChip {
                    required property var modelData
                    text: modelData.label
                    variant: "outline"
                    enabled: !AiMusic.running
                    tooltip: modelData.text
                    onClicked: root.addStyle(modelData.text)
                }
            }
        }

        ThemedCheckBox {
            id: instrumentalBox
            visible: root.canInstrumental
            enabled: !AiMusic.running
            text: qsTr("Instrumental (no vocals)")
            checked: LayoutMemory.layoutNumber("aiMusic/instrumental", 0) === 1
            onToggled: LayoutMemory.setLayoutNumber("aiMusic/instrumental", checked ? 1 : 0)
        }

        ThemedLabel {
            visible: !root.instrumental
            text: root.current && root.current.needsLyrics ? qsTr("Lyrics (needed)") : qsTr("Lyrics (leave empty for an instrumental)")
        }

        ThemedTextArea {
            id: lyricsArea
            visible: !root.instrumental
            width: parent.width
            height: 150
            enabled: !AiMusic.running
            wrapMode: TextEdit.Wrap
            placeholderText: qsTr("[Verse]\nCity lights are shining low\n\n[Chorus]\nTurn it up and let it fly")
            text: LayoutMemory.layoutString("aiMusic/lyrics", "")
            onTextChanged: LayoutMemory.setLayoutString("aiMusic/lyrics", text)
        }

        AiHint {
            visible: !root.instrumental
            text: qsTr("Put [Verse], [Chorus], [Bridge] or [Outro] on their own lines to shape the song. Only use lyrics you wrote or may use.")
        }

        Column {
            width: parent.width
            spacing: Theme.spacingXs
            visible: !!root.current && root.current.chooseLength

            ThemedLabel { text: qsTr("Length: %1").arg(root.clock(lengthSlider.value)) }

            ThemedSlider {
                id: lengthSlider
                width: parent.width
                enabled: !AiMusic.running
                from: 10
                to: root.current && root.current.maxSeconds > 0 ? root.current.maxSeconds : 240
                stepSize: 5
                value: LayoutMemory.layoutNumber("aiMusic/seconds", root.current ? root.current.defaultSeconds : 60)
                valueFormatter: v => root.clock(v)
                onMoved: LayoutMemory.setLayoutNumber("aiMusic/seconds", value)
            }
        }

        AiHint {
            visible: !!root.current && !root.current.chooseLength
            text: qsTr("%1 makes the song as long as the lyrics: about five seconds a line.").arg(root.current ? root.current.name : "")
        }

        ThemedCheckBox {
            id: reuseSeed
            visible: !!AiMusic.lastSong.modelId && !!root.current && AiMusic.lastSong.modelId === root.current.id
            enabled: !AiMusic.running
            text: qsTr("Same seed as the last song (%1), to change the words or style but keep its feel").arg(AiMusic.lastSong.seed || "")
        }

        ThemedCheckBox {
            visible: AiMusic.engineInstalled
            enabled: !AiMusic.running
            text: qsTr("Use the processor instead of the graphics card (slow; for when the card runs out of memory)")
            checked: AiMusic.forceProcessor
            onToggled: AiMusic.forceProcessor = checked
        }

        Flow {
            width: parent.width
            spacing: Theme.spacingSm
            visible: !AiMusic.running

            ThemedButton {
                text: qsTr("Make song")
                glyph: Theme.icons.music
                variant: "primary"
                enabled: !!root.current && root.current.placement !== "too-big" && styleArea.text.trim().length > 0
                tooltip: qsTr("Makes the song and puts it in Media")
                onClicked: root.make(false)
            }
            ThemedButton {
                text: qsTr("Make and add to timeline")
                glyph: Theme.icons.plus
                variant: "secondary"
                enabled: !!root.current && root.current.placement !== "too-big" && styleArea.text.trim().length > 0
                tooltip: qsTr("Makes the song and places it on a free audio track at the playhead")
                onClicked: root.make(true)
            }
        }

        AiJobStatus {
            width: parent.width
            running: AiMusic.running
            progress: AiMusic.progress
            status: AiMusic.status
            cancelTooltip: qsTr("Stop making this song")
            onCancelRequested: AiMusic.cancel()
        }

        AiHint {
            visible: !AiMusic.running && root.resultText.length > 0
            warning: !root.resultOk
            text: root.resultText
        }
    }

    // ---- Models ----------------------------------------------------------------------------------
    Column {
        width: root.contentWidth
        spacing: Theme.spacingSm

        ThemedLabel {
            text: root.anyInstalled ? qsTr("Models") : qsTr("Pick a model to download")
            size: "sm"
            tone: "default"
        }

        AiHint {
            visible: !root.anyInstalled
            text: qsTr("Each model is a one-time download of several gigabytes and runs on this computer. ACE-Step 1.5 is the best start. Remove them any time in Settings › Storage.")
        }

        Repeater {
            model: AiMusic.models
            AiMusicModelCard {
                required property var modelData
                width: root.contentWidth
                info: modelData
                blurb: root.blurbs[modelData.id] || ""
                tryUrl: root.tryUrls[modelData.id] || ""
            }
        }

        AiHint {
            visible: (AiMusic.models || []).length === 0
            text: qsTr("AI music is not available on this computer yet: its engine has builds for Windows and Linux (64-bit) only.")
        }
    }
}
