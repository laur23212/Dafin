import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import Drift
// Subtitles tab: timed caption clips, .srt import, and auto-caption from speech.
Item {
    id: root

    // A clip landed on the timeline. The phone shell closes the sheet on this —
    // the thing you came for is behind it. Auto-caption deliberately does not
    // emit it: its progress and cancel button live in this sheet.
    signal added()

    Flickable {
        anchors.fill: parent
        contentWidth: width
        contentHeight: subtitleColumn.height + Theme.spacing3xl
        clip: true
        ScrollBar.vertical: AppScrollBar { }

        Column {
            id: subtitleColumn
            x: Theme.pagePadding
            width: parent.width - Theme.pagePadding * 2
            spacing: Theme.spacingLg
            topPadding: Theme.pagePadding

            readonly property real contentWidth: width

            // Same transcriber as the clip inspector's Audio tab, first in the tab because it is
            // what most people come here for. It runs on this computer (local Whisper, no
            // account, no cloud) and transcribes the selected clip, so it stays disabled until a
            // video or audio clip is picked.
            Text {
                width: subtitleColumn.contentWidth
                text: qsTr("Auto captions")
                color: Theme.c.subtitlesTab.foreground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
            }

            Text {
                width: subtitleColumn.contentWidth
                wrapMode: Text.WordWrap
                text: root.captionTargetReady
                      ? qsTr("Creates captions from the speech in the selected clip, on this computer. Free, no account.")
                      : qsTr("Select a video or audio clip on the timeline first.")
                color: Theme.c.subtitlesTab.foregroundMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
            }

            // The transcriber ships as an addon, and so does the runtime it needs; without
            // both there are no languages to list and nothing to run, so offer the download
            // in place of the controls.
            ThemedComboBox {
                id: captionLanguageBox
                visible: root.whisperReady
                width: subtitleColumn.contentWidth
                enabled: root.captionTargetReady && !EditorState.subtitleGenerating
                textRole: "label"
                valueRole: "code"
                model: EditorState.whisperLanguages()
                Component.onCompleted: currentIndex = 0
            }

            ThemedComboBox {
                id: captionWordsBox
                visible: root.whisperReady
                width: subtitleColumn.contentWidth
                enabled: root.captionTargetReady && !EditorState.subtitleGenerating
                textRole: "label"
                valueRole: "words"
                model: root.captionLengthOptions
                Component.onCompleted: currentIndex = 0
            }

            Text {
                visible: root.whisperReady && captionWordsBox.currentValue > 0
                width: subtitleColumn.contentWidth
                wrapMode: Text.WordWrap
                text: qsTr("Shorter captions are timed by splitting each phrase evenly, so they can drift slightly out of sync with the speech.")
                color: Theme.c.subtitlesTab.foregroundMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
            }

            // Caption look: the same text presets as Titles, narrowed to captions. Picked before
            // generating, the look is applied to the new caption clip; with a caption clip
            // selected, a click restyles it at once.
            Text {
                visible: root.whisperReady && root.captionStyles.length > 0
                width: subtitleColumn.contentWidth
                wrapMode: Text.WordWrap
                text: root.captionClipIsSubtitle
                      ? qsTr("Style — click to restyle the selected captions")
                      : qsTr("Style — used for the next auto captions")
                color: Theme.c.subtitlesTab.foregroundMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
            }

            Flow {
                id: styleFlow
                visible: root.whisperReady && root.captionStyles.length > 0
                width: subtitleColumn.contentWidth
                spacing: Theme.spacingMd
                enabled: !EditorState.subtitleGenerating

                readonly property real cardWidth: Math.floor((width - spacing) / 2)

                Repeater {
                    model: root.captionStyles

                    delegate: Item {
                        id: styleCard
                        required property var modelData
                        width: styleFlow.cardWidth
                        height: thumb.implicitHeight + styleName.implicitHeight + Theme.spacingXs

                        TextStylePackThumb {
                            id: thumb
                            width: parent.width
                            implicitWidth: parent.width
                            presetId: styleCard.modelData.id
                            selected: root.chosenStyle === styleCard.modelData.id
                            hovered: styleMouse.containsMouse
                        }

                        Text {
                            id: styleName
                            anchors.top: thumb.bottom
                            anchors.topMargin: Theme.spacingXs
                            width: parent.width
                            elide: Text.ElideRight
                            text: styleCard.modelData.label
                            color: root.chosenStyle === styleCard.modelData.id
                                   ? Theme.c.subtitlesTab.foreground
                                   : Theme.c.subtitlesTab.foregroundMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeXs
                        }

                        MouseArea {
                            id: styleMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.pickStyle(styleCard.modelData.id)
                        }
                    }
                }
            }

            ThemedButton {
                visible: root.whisperReady && !EditorState.subtitleGenerating
                width: subtitleColumn.contentWidth
                text: qsTr("Add auto captions")
                variant: "primary"
                glyph: Theme.icons.captions
                tooltip: root.captionTargetReady
                         ? qsTr("Create captions from the selected clips' speech — several clips become one caption clip")
                         : qsTr("Select a video or audio clip first")
                enabled: root.captionTargetReady
                onClicked: {
                    const lang = captionLanguageBox.currentValue !== undefined
                                 ? captionLanguageBox.currentValue
                                 : ""
                    // The result is styled when the generator reports back; it can report
                    // before this call returns (a stored transcript needs no model).
                    root.styleNextCaptions = root.chosenStyle.length > 0
                    if (!EditorState.generateSubtitlesForSelection(lang, captionWordsBox.currentValue))
                        root.styleNextCaptions = false
                }
            }

            Column {
                visible: root.whisperReady && EditorState.subtitleGenerating
                width: subtitleColumn.contentWidth
                spacing: Theme.spacingMd

                Text {
                    width: parent.width
                    text: EditorState.subtitleGenStatus.length > 0
                          ? EditorState.subtitleGenStatus
                          : qsTr("Creating captions… %1%").arg(Math.round(EditorState.subtitleGenProgress * 100))
                    color: Theme.c.subtitlesTab.statusForeground
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                    elide: Text.ElideRight
                }

                Rectangle {
                    width: parent.width
                    height: Theme.spacingMd
                    radius: Theme.c.subtitlesTab.meterRadius
                    color: Theme.c.subtitlesTab.meterBackground

                    Rectangle {
                        width: parent.width * Math.max(0, Math.min(1, EditorState.subtitleGenProgress))
                        height: parent.height
                        radius: parent.radius
                        color: Theme.c.subtitlesTab.accent

                        Behavior on width {
                            NumberAnimation { duration: Theme.durationBase; easing.type: Theme.easing }
                        }
                    }
                }

                ThemedButton {
                    text: qsTr("Cancel")
                    variant: "destructive"
                    glyph: Theme.icons.x
                    tooltip: qsTr("Stop creating captions")
                    onClicked: EditorState.cancelSubtitleGeneration()
                }
            }

            ThemedButton {
                visible: !root.whisperReady
                width: subtitleColumn.contentWidth
                text: root.runtimeReady
                      ? qsTr("Download speech recognition (about 670 MB)")
                      : qsTr("Install AI engine first")
                variant: "primary"
                glyph: Theme.icons.download
                tooltip: qsTr("Needed for auto captions from speech")
                onClicked: ShellBridge.main.openAddonManager(
                    root.runtimeReady ? "whisper-model" : "onnxruntime")
            }

            Rectangle {
                width: subtitleColumn.contentWidth
                height: Theme.c.subtitlesTab.borderWidth
                color: Theme.c.subtitlesTab.border
            }

            Text {
                width: subtitleColumn.contentWidth
                wrapMode: Text.WordWrap
                text: qsTr("Subtitle track — one clip holds many timed captions. Place it on the timeline, trim its length, then add caption lines at each moment in the clip panel.")
                color: Theme.c.subtitlesTab.foregroundMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
            }

            ThemedButton {
                text: qsTr("Add subtitle clip")
                variant: "secondary"
                glyph: Theme.icons.captions
                onClicked: {
                    EditorState.addSubtitleClip(-1)
                    root.added()
                }
            }

            ThemedButton {
                text: qsTr("Import subtitle file")
                variant: "secondary"
                glyph: Theme.icons.upload
                tooltip: qsTr("Import a .srt or .vtt file as a subtitle clip")
                onClicked: {
                    const url = FileDialogs.openFile(
                        qsTr("Import Subtitles"),
                        [qsTr("Subtitles (*.srt *.vtt)"), qsTr("All files (*)")])
                    if (url != "") {
                        EditorState.importSubtitleFile(url, -1)
                        root.added()
                    }
                }
            }
        }
    }

    // "Recommended" packs by display width like openai-whisper does; the numbered entries cap
    // words per caption on top of that.
    readonly property var captionLengthOptions: {
        const options = [{ label: qsTr("Recommended caption length"), words: 0 }]
        options.push({ label: qsTr("1 word per caption"), words: 1 })
        for (let n = 2; n <= 8; ++n)
            options.push({ label: qsTr("%1 words per caption").arg(n), words: n })
        return options
    }

    property bool whisperReady: Addons.hasKind("whisper-model")
                                && Addons.runtimeAvailable()
    property bool runtimeReady: Addons.runtimeAvailable()

    // Caption looks offered in the picker: the Captions category of the Titles presets plus the
    // word-by-word packs, the dynamic ones first. Read once; the list only changes when a
    // template is installed.
    property var captionStyles: []
    property string chosenStyle: ""
    // Set while a generation started from this tab is running; the finished caption clip is
    // styled with chosenStyle and the flag cleared.
    property bool styleNextCaptions: false

    readonly property var preferredStyleOrder: [
        "hormozi", "karaoke-pop", "karaoke-highlight", "one-word-color", "word-background",
        "word-outline", "caption", "dafin.readable-caption", "subtitle"
    ]

    function loadCaptionStyles() {
        const all = EditorState.textPresets()
        const byId = {}
        for (const preset of all)
            byId[preset.id] = preset
        const picked = []
        const seen = {}
        for (const id of root.preferredStyleOrder) {
            if (byId[id] !== undefined) {
                picked.push(byId[id])
                seen[id] = true
            }
        }
        for (const preset of all) {
            if (!seen[preset.id] && preset.panelCategory === "captions")
                picked.push(preset)
        }
        root.captionStyles = picked
        if (root.chosenStyle.length === 0 && picked.length > 0)
            root.chosenStyle = picked[0].id
    }

    function pickStyle(id) {
        root.chosenStyle = id
        // A caption clip in hand is restyled at once, as one undo step; otherwise the pick waits
        // for the next auto captions.
        if (root.captionClipIsSubtitle)
            EditorState.applyTextPreset(EditorState.selectedTrack, EditorState.selectedClip, id)
    }

    Component.onCompleted: loadCaptionStyles()

    readonly property string captionClipKind: {
        const data = EditorState.selectedClipData
        return (data && data.kind) ? data.kind : ""
    }
    readonly property bool captionTargetReady: captionClipKind === "video"
                                               || captionClipKind === "audio"
    readonly property bool captionClipIsSubtitle: captionClipKind === "subtitle"

    // The generator selects the caption clip it made before it reports, so the selection is the
    // new clip here.
    Connections {
        target: EditorState
        function onSubtitleGenerationFinished(ok, message) {
            if (!root.styleNextCaptions)
                return
            root.styleNextCaptions = false
            // Read the clip itself, not captionClipIsSubtitle: that binding may not have caught up.
            const clip = EditorState.selectedClipData
            if (ok && root.chosenStyle.length > 0 && clip && clip.kind === "subtitle")
                EditorState.applyTextPreset(EditorState.selectedTrack, EditorState.selectedClip,
                                            root.chosenStyle)
        }
    }

    Connections {
        target: Addons
        function onKindChanged(kind) {
            if (kind !== "whisper-model" && kind !== "onnxruntime")
                return
            root.runtimeReady = Addons.runtimeAvailable()
            root.whisperReady = Addons.hasKind("whisper-model")
                                && root.runtimeReady
        }
    }
}
