import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Drift

// Dafin: shown after a project opens with media files that could not be found. It lists them
// (EditorState.bin.missingMediaList): the files that must be found again first, each with its own
// Relink…, then derived files (mattes, face tracks, depth maps) that re-running their tool can
// re-make. Thumbnails and filmstrips are rebuilt on their own and never listed. "Find in folder…"
// walks the chosen folder (and the folders inside it) by name and size. Every relink is one
// undoable edit; nothing is repaired, deleted or repointed without the person choosing it.
ThemedDialog {
    id: root

    property int count: 0
    property var entries: []
    // Dafin: the missing files Dafin downloaded itself, and how many are being fetched again.
    property var restorable: []
    property int restoring: 0

    title: qsTr("Some media can’t be found")
    acceptText: qsTr("Find in folder…")
    rejectText: qsTr("Later")
    rejectVariant: "secondary"
    preferredWidth: 560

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

    onAccepted: {
        var url = FileDialogs.openDirectory(qsTr("Find Missing Media"))
        if (!url || url.toString() === "")
            return
        var found = EditorState.bin.relinkMissingFromFolder(url)
        const unsure = EditorState.bin.ambiguousRelinks()
        if (unsure > 0)
            Toasts.warning(qsTr("%n file(s) have more than one possible match there. Use Relink… to choose each.", "", unsure))
        else if (found === 0)
            Toasts.warning(qsTr("No missing files were found in that folder."))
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
            text: qsTr("%n media file(s) used by this project are missing. Relink each one, or pick the folder they are in now (or a folder above it) and Dafin will look for them by name and size.", "", root.count)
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
