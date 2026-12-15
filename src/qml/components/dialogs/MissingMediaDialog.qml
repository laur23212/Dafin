import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Drift

// Dafin: shown after a project opens with media files that could not be found. It lists them
// (EditorState.bin.missingMediaList): the files that must be found again first, each with its own
// Relink…, then derived files (mattes, face tracks, depth maps) that re-running their tool can
// re-make. Thumbnails and filmstrips are rebuilt on their own and never listed. "Add folder…" builds
// a list of places to look (an SD card, the desktop, a backup drive); "Search" walks all of them, and
// the folders inside them, by name and size in one go. The dialog stays open after a search, so
// more folders can be added for what is still missing; it can be opened again at any time from the
// Media bin's missing-media bar or File › Find missing media…. Every relink is one undoable edit;
// nothing is repaired, deleted or repointed without the person choosing it.
ThemedDialog {
    id: root

    property int count: 0
    property var entries: []
    // Dafin: the missing files Dafin downloaded itself, and how many are being fetched again.
    property var restorable: []
    property int restoring: 0
    // Dafin: the folders to search, [{ url, text }], kept while the dialog lives so a second search
    // for what is still missing does not need them picked again.
    property var folders: []

    title: qsTr("Some media can’t be found")
    // The search button lives in the footer extras: the dialog has to stay open after a search.
    showAccept: false
    rejectText: qsTr("Close")
    rejectVariant: "secondary"
    preferredWidth: 600

    footerExtra: [
        ThemedButton {
            text: root.folders.length > 1 ? qsTr("Search %n folder(s)", "", root.folders.length)
                                          : qsTr("Search folder")
            variant: "primary"
            enabled: root.folders.length > 0
            onClicked: root.searchFolders()
        }
    ]

    function refresh() {
        entries = EditorState.bin.missingMediaList()
        var needed = 0
        for (var i = 0; i < entries.length; ++i) {
            if (!entries[i].regenerable)
                ++needed
        }
        count = needed
        restorable = OnlineAssets.restorableDownloads(entries.map(function (e) { return e.path }))
    }

    function downloadAgain() {
        const paths = restorable
        restoring = paths.length
        OnlineAssets.restoreDownloads(paths)
    }

    function openFor(missing) {
        refresh()
        if (entries.length === 0)
            count = missing
        open()
    }

    function relinkOne(entry) {
        var url = FileDialogs.openFile(qsTr("Relink %1").arg(entry.name), [qsTr("All files (*)")])
        if (!url || url.toString() === "")
            return
        if (!EditorState.bin.relinkMissingFile(entry.path, url))
            Toasts.warning(qsTr("That file could not be used for %1.").arg(entry.name))
        refresh()
    }

    function folderText(url) {
        var text = decodeURIComponent(url.toString().replace(/^file:\/\//, ""))
        // file:///E:/clips -> E:/clips (a leading slash only belongs before a Unix path).
        if (/^\/[A-Za-z]:/.test(text))
            text = text.slice(1)
        return text
    }

    function addFolder() {
        var url = FileDialogs.openDirectory(qsTr("Add a folder to search"))
        if (!url || url.toString() === "")
            return
        var text = folderText(url)
        for (var i = 0; i < folders.length; ++i) {
            if (folders[i].text === text)
                return
        }
        folders = folders.concat([{ "url": url, "text": text }])
    }

    function removeFolder(index) {
        var next = folders.slice()
        next.splice(index, 1)
        folders = next
    }

    function searchFolders() {
        if (folders.length === 0)
            return
        var urls = folders.map(function (f) { return f.url })
        var found = EditorState.bin.relinkMissingFromFolders(urls)
        var unsure = EditorState.bin.ambiguousRelinks()
        refresh()
        if (unsure > 0)
            Toasts.warning(qsTr("%n file(s) have more than one possible match there. Use Relink… to choose each.", "", unsure))
        else if (found === 0)
            Toasts.warning(qsTr("No missing files were found in those folders. Is the SD card or drive plugged in?"))
        if (EditorState.bin.missingMediaCount() === 0 && entries.length === 0)
            close()
    }

    Connections {
        target: OnlineAssets
        function onDownloadRestored(path) {
            root.restoring = Math.max(0, root.restoring - 1)
            root.refresh()
            if (root.entries.length === 0)
                root.close()
        }
        function onDownloadRestoreFailed(path, message) {
            root.restoring = Math.max(0, root.restoring - 1)
        }
    }

    contentItem: ColumnLayout {
        spacing: Theme.spacingMd
        width: parent ? parent.width : 520

        ThemedLabel {
            Layout.fillWidth: true
            size: "sm"
            wrapMode: Text.WordWrap
            text: qsTr("%n media file(s) used by this project are missing. Add the folders they are in now (an SD card, the desktop, a backup drive, or a folder above them) and Dafin will look through all of them by name and size. Or relink the files one at a time.", "", root.count)
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm

            ThemedLabel {
                Layout.fillWidth: true
                size: "sm"
                font.bold: true
                text: root.folders.length > 0 ? qsTr("Folders to search") : qsTr("No folders added yet")
            }

            ThemedButton {
                variant: "secondary"
                text: qsTr("Add folder…")
                onClicked: root.addFolder()
            }
        }

        Repeater {
            model: root.folders

            RowLayout {
                id: folderRow
                Layout.fillWidth: true
                spacing: Theme.spacingSm

                required property var modelData
                required property int index

                ThemedLabel {
                    Layout.fillWidth: true
                    size: "sm"
                    elide: Text.ElideMiddle
                    text: folderRow.modelData.text
                }

                ThemedButton {
                    variant: "secondary"
                    text: qsTr("Remove")
                    onClicked: root.removeFolder(folderRow.index)
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm
            visible: root.restorable.length > 0

            ThemedLabel {
                Layout.fillWidth: true
                size: "sm"
                wrapMode: Text.WordWrap
                text: qsTr("%n of these were downloaded through Dafin and can be downloaded again, if the source still offers them.", "", root.restorable.length)
            }

            ThemedButton {
                text: root.restoring > 0 ? qsTr("Downloading…") : qsTr("Download again")
                enabled: root.restoring === 0
                onClicked: root.downloadAgain()
            }
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, 320)
            clip: true
            visible: root.entries.length > 0

            ColumnLayout {
                width: parent ? parent.width : 520
                spacing: Theme.spacingXs

                Repeater {
                    model: root.entries

                    ColumnLayout {
                        id: row
                        Layout.fillWidth: true
                        spacing: 0

                        required property var modelData
                        required property int index

                        ThemedLabel {
                            Layout.fillWidth: true
                            Layout.topMargin: Theme.spacingSm
                            size: "sm"
                            font.bold: true
                            visible: row.modelData.regenerable
                                     && (row.index === 0 || !root.entries[row.index - 1].regenerable)
                            text: qsTr("Can be re-made by running their tool again")
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spacingSm

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0

                                ThemedLabel {
                                    Layout.fillWidth: true
                                    size: "sm"
                                    elide: Text.ElideMiddle
                                    text: row.modelData.name
                                }
                                ThemedLabel {
                                    Layout.fillWidth: true
                                    size: "xs"
                                    opacity: 0.7
                                    elide: Text.ElideMiddle
                                    text: row.modelData.where !== ""
                                          ? row.modelData.place + " · " + row.modelData.where + " · " + row.modelData.path
                                          : row.modelData.place + " · " + row.modelData.path
                                }
                            }

                            ThemedButton {
                                variant: "secondary"
                                text: qsTr("Relink…")
                                onClicked: root.relinkOne(row.modelData)
                            }
                        }
                    }
                }
            }
        }
    }
}
