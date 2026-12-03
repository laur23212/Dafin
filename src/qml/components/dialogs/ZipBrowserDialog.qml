import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtMultimedia
import Drift

// Dafin: the files in a ZIP that is not a Dafin project (footage from a client, a sticker pack),
// read from the archive's directory without unpacking it. Picking a file previews it; Import adds
// the ticked files to Media, Add to timeline also places them. Only the files chosen are unpacked,
// each checked against its checksum as it lands, into a cache folder of this archive's own; from
// then on they travel inside the project (a .drift or .zip save embeds them). Add files… puts more
// files into the archive itself, again without unpacking it (EditorState.projectFile.addFilesToZip).
ThemedDialog {
    id: root

    property url zipUrl: ""
    property var entries: []
    property var checked: ({})
    property string filter: ""
    property int currentIndex: -1
    // The preview: the unpacked file of the current entry, and its kind.
    property url previewUrl: ""
    property string previewKind: ""
    property string previewName: ""
    readonly property var shown: {
        const q = root.filter.trim().toLowerCase()
        if (q.length === 0)
            return root.entries
        return root.entries.filter(e => e.name.toLowerCase().indexOf(q) >= 0)
    }
    readonly property int checkedCount: {
        let n = 0
        for (const k in root.checked)
            n += root.checked[k] ? 1 : 0
        return n
    }

    title: qsTr("Files in %1").arg(decodeURIComponent(String(zipUrl).split("/").pop()))
    acceptText: qsTr("Import to Media")
    rejectText: qsTr("Close")
    rejectVariant: "secondary"
    acceptEnabled: checkedCount > 0 && !EditorState.projectFile.zipBusy
    preferredWidth: 860

    function openFor(url) {
        zipUrl = url
        checked = ({})
        filter = ""
        currentIndex = -1
        clearPreview()
        refresh()
        open()
    }

    function refresh() {
        entries = EditorState.projectFile.zipEntries(zipUrl)
    }

    function clearPreview() {
        player.stop()
        previewUrl = ""
        previewKind = ""
        previewName = ""
    }

    function toggle(name) {
        const next = Object.assign({}, checked)
        next[name] = !next[name]
        checked = next
    }

    function checkedNames() {
        let names = []
        for (const e of entries) {
            if (checked[e.name] && e.readable)
                names.push(e.name)
        }
        return names
    }

    function preview(entry) {
        clearPreview()
        if (!entry.readable) {
            Toasts.warning(qsTr("%1 is encrypted or uses a compression Dafin can’t read.").arg(entry.fileName))
            return
        }
        if (entry.kind !== "image" && entry.kind !== "video" && entry.kind !== "audio")
            return
        previewName = entry.name
        EditorState.projectFile.extractFromZip(zipUrl, [entry.name], "preview")
    }

    function humanSize(bytes) {
        if (bytes >= 1024 * 1024 * 1024)
            return qsTr("%1 GB").arg((bytes / (1024 * 1024 * 1024)).toFixed(1))
        if (bytes >= 1024 * 1024)
            return qsTr("%1 MB").arg((bytes / (1024 * 1024)).toFixed(1))
        if (bytes >= 1024)
            return qsTr("%1 KB").arg(Math.round(bytes / 1024))
        return qsTr("%1 B").arg(bytes)
    }

    function kindLabel(kind) {
        switch (kind) {
        case "video": return qsTr("Video")
        case "audio": return qsTr("Audio")
        case "image": return qsTr("Image")
        case "font": return qsTr("Font")
        case "lottie": return qsTr("Animation")
        case "subtitle": return qsTr("Subtitles")
        case "project": return qsTr("Project")
        default: return qsTr("File")
        }
    }

    // "import" → Media; "timeline" → Media, then onto the timeline at the playhead.
    function importChecked(purpose) {
        const names = checkedNames()
        if (names.length === 0)
            return
        EditorState.projectFile.extractFromZip(zipUrl, names, purpose)
    }

    onAccepted: importChecked("import")
    onClosed: clearPreview()

    Connections {
        target: EditorState.projectFile

        function onZipEntriesReady(purpose, zip, fileUrls, error) {
            if (String(zip) !== String(root.zipUrl) || error.length > 0 || fileUrls.length === 0)
                return
            if (purpose === "preview") {
                const entry = root.entries.find(e => e.name === root.previewName)
                if (!entry)
                    return
                root.previewKind = entry.kind
                root.previewUrl = fileUrls[0]
                if (entry.kind !== "image") {
                    player.source = fileUrls[0]
                    player.play()
                }
                return
            }
            if (purpose !== "import" && purpose !== "timeline")
                return
            EditorState.projectFile.keepImportedZipFiles(fileUrls)
            MediaImport.importUrls(fileUrls, false, function (added) {
                if (purpose !== "timeline" || added === 0)
                    return
                let ids = []
                for (const u of fileUrls) {
                    const index = AssetLibrary.indexOfUrl(u)
                    if (index >= 0)
                        ids.push(AssetLibrary.assetIdAt(index))
                }
                if (ids.length === 1)
                    EditorState.addClipFromAsset(AssetLibrary.indexOfId(ids[0]))
                else if (ids.length > 1)
                    EditorState.addClipsFromAssets(ids)
            })
        }

        function onZipFilesAdded(zip, ok) {
            if (ok && String(zip) === String(root.zipUrl))
                root.refresh()
        }
    }

    footerExtra: [
        ThemedButton {
            text: qsTr("Add files…")
            variant: "secondary"
            enabled: !EditorState.projectFile.zipBusy
            tooltip: qsTr("Put more files into this archive without unpacking it")
            onClicked: {
                const urls = FileDialogs.openFiles(qsTr("Add files to the archive"), [qsTr("All files (*)")])
                if (urls && urls.length > 0)
                    EditorState.projectFile.addFilesToZip(root.zipUrl, urls, "")
            }
        },
        ThemedButton {
            text: qsTr("Add to timeline")
            variant: "secondary"
            enabled: root.checkedCount > 0 && !EditorState.projectFile.zipBusy
            onClicked: {
                root.importChecked("timeline")
                root.close()
            }
        }
    ]

    contentItem: RowLayout {
        spacing: Theme.spacingLg
        width: parent ? parent.width : 820
        implicitHeight: 440

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.spacingSm

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSm

                ThemedTextField {
                    Layout.fillWidth: true
                    placeholderText: qsTr("Search the archive")
                    text: root.filter
                    onTextEdited: root.filter = text
                }
                ThemedButton {
                    text: root.checkedCount === root.shown.length && root.shown.length > 0
                          ? qsTr("Select none") : qsTr("Select all")
                    variant: "ghost"
                    onClicked: {
                        const all = root.checkedCount !== root.shown.length
                        const next = Object.assign({}, root.checked)
                        for (const e of root.shown)
                            next[e.name] = all && e.readable
                        root.checked = next
                    }
                }
            }

            ListView {
                id: list
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: root.shown
                currentIndex: root.currentIndex
                ScrollBar.vertical: AppScrollBar { }

                delegate: Rectangle {
                    id: row
                    required property var modelData
                    required property int index
                    width: ListView.view.width
                    height: 36
                    radius: Theme.radiusSm
                    color: row.index === root.currentIndex ? Theme.c.semantic.primarySubtle
                                                          : (rowHover.hovered ? Theme.c.semantic.hover : "transparent")
                    opacity: row.modelData.readable ? 1.0 : 0.5

                    HoverHandler { id: rowHover }
                    TapHandler {
                        onTapped: {
                            root.currentIndex = row.index
                            root.preview(row.modelData)
                        }
                        onDoubleTapped: root.toggle(row.modelData.name)
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.spacingSm
                        anchors.rightMargin: Theme.spacingSm
                        spacing: Theme.spacingSm

                        ThemedCheckBox {
                            enabled: row.modelData.readable
                            checked: !!root.checked[row.modelData.name]
                            onToggled: root.toggle(row.modelData.name)
                        }
                        ThemedLabel {
                            Layout.preferredWidth: 72
                            size: "xs"
                            tone: "muted"
                            text: root.kindLabel(row.modelData.kind)
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            ThemedLabel {
                                Layout.fillWidth: true
                                size: "sm"
                                tone: "default"
                                elide: Text.ElideMiddle
                                text: row.modelData.fileName
                            }
                            ThemedLabel {
                                Layout.fillWidth: true
                                size: "xs"
                                tone: "muted"
                                elide: Text.ElideMiddle
                                visible: row.modelData.folder.length > 0
                                text: row.modelData.folder
                            }
                        }
                        ThemedLabel {
                            size: "xs"
                            tone: "muted"
                            text: root.humanSize(row.modelData.size)
                        }
                    }
                }

                ThemedLabel {
                    anchors.centerIn: parent
                    visible: list.count === 0
                    size: "sm"
                    tone: "muted"
                    text: root.entries.length === 0 ? qsTr("This archive has no files Dafin can show.")
                                                    : qsTr("No files match.")
                }
            }

            ThemedLabel {
                Layout.fillWidth: true
                size: "xs"
                tone: "muted"
                wrapMode: Text.WordWrap
                text: EditorState.projectFile.zipBusy
                      ? qsTr("Working on the archive…")
                      : qsTr("%n file(s) selected. Only the files you import are unpacked; the archive stays as it is.", "", root.checkedCount)
            }
        }

        // Preview of the file picked in the list.
        Rectangle {
            Layout.preferredWidth: 320
            Layout.fillHeight: true
            radius: Theme.radiusMd
            color: Theme.c.semantic.panelAccent

            Image {
                anchors.fill: parent
                anchors.margins: Theme.spacingSm
                visible: root.previewKind === "image"
                source: root.previewKind === "image" ? root.previewUrl : ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                sourceSize.width: 640
            }

            VideoOutput {
                id: previewVideo
                anchors.fill: parent
                anchors.margins: Theme.spacingSm
                visible: root.previewKind === "video"
            }

            MediaPlayer {
                id: player
                videoOutput: previewVideo
                audioOutput: AudioOutput { }
                loops: MediaPlayer.Infinite
            }

            ColumnLayout {
                anchors.centerIn: parent
                width: parent.width - 2 * Theme.spacingLg
                visible: root.previewKind !== "image" && root.previewKind !== "video"
                spacing: Theme.spacingSm

                ThemedLabel {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    size: "sm"
                    tone: "muted"
                    wrapMode: Text.WordWrap
                    text: root.previewKind === "audio"
                          ? qsTr("Playing %1").arg(root.previewName.split("/").pop())
                          : (root.previewName.length > 0 && EditorState.projectFile.zipBusy
                             ? qsTr("Opening…")
                             : qsTr("Pick an image, video or sound to preview it."))
                }
                ThemedButton {
                    Layout.alignment: Qt.AlignHCenter
                    visible: root.previewKind === "audio"
                    text: player.playbackState === MediaPlayer.PlayingState ? qsTr("Pause") : qsTr("Play")
                    onClicked: player.playbackState === MediaPlayer.PlayingState ? player.pause() : player.play()
                }
            }
        }
    }
}
