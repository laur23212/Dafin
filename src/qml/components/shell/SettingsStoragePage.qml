pragma ComponentBehavior: Bound
import QtQuick
import Drift

// Dafin: Settings > Storage. How much room Dafin takes on this computer, as a bar split by what
// takes it (like a console's storage screen), then everything Dafin keeps with its size and a
// bin to remove it. Folders that only Dafin reads from (linked effect folders, project data) get
// a folder button that opens them, so you can delete what you don't need yourself.
// Sizes come from StorageUsage (real folder sizes, counted in the background).
SettingsPage {
    id: page

    pageId: "storage"
    title: qsTr("Storage")

    // One line of the lists below: what it is, its size, then a folder button and/or a bin.
    component StorageRow: Item {
        id: row

        required property var item
        readonly property bool confirming: page.confirmId === row.item.id
        readonly property bool removable: row.item.kind === "addon" || row.item.kind === "cache"
        // The folder is being deleted in the background: show a spinner instead of the button.
        readonly property bool removing: row.item.kind === "addon"
            && Addons.uninstalling.indexOf(row.item.addonId) >= 0
        readonly property bool busyElsewhere: row.item.kind === "cache"
            ? EditorState.preferences.cacheBusy
            : (EditorState.ai.captioning || EditorState.denoise.running || EditorState.tts.running
               || EditorState.segmentation.running || EditorState.vocals.running)

        height: Math.max(Theme.controlHeight + Theme.spacingMd, texts.implicitHeight + Theme.spacingMd * 2)

        Rectangle {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: 4
            height: row.height - Theme.spacingMd * 2
            radius: 2
            color: page.colorOf(row.item.category)
        }

        Column {
            id: texts
            anchors.left: parent.left
            anchors.leftMargin: Theme.spacingMd + 4
            anchors.right: sizeLabel.left
            anchors.rightMargin: Theme.spacingMd
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            Text {
                width: parent.width
                text: row.item.name
                color: Theme.c.settingsRow.foreground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBase
                elide: Text.ElideRight
            }
            Text {
                width: parent.width
                visible: text.length > 0
                text: row.item.detail
                color: Theme.c.settingsRow.foregroundMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
                elide: Text.ElideMiddle
            }
        }

        Text {
            id: sizeLabel
            anchors.right: openCell.left
            anchors.rightMargin: Theme.spacingMd
            anchors.verticalCenter: parent.verticalCenter
            width: 84
            horizontalAlignment: Text.AlignRight
            text: page.sizeText(row.item.bytes)
            color: Theme.c.settingsRow.foreground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
        }

        Item {
            id: openCell
            anchors.right: removeCell.left
            anchors.rightMargin: Theme.spacingXs
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.iconButtonSize
            height: Theme.iconButtonSize

            IconButton {
                anchors.fill: parent
                visible: row.item.kind !== "addon"
                glyph: Theme.icons.folder
                tooltip: qsTr("Open this folder")
                Accessible.name: qsTr("Open the folder of %1").arg(row.item.name)
                onClicked: Qt.openUrlExternally(StorageUsage.folderUrl(row.item.path))
            }
        }

        Item {
            id: removeCell
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: 124
            height: Theme.controlHeight

            ThemedButton {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                visible: row.removable && !row.removing
                enabled: !row.busyElsewhere
                variant: row.confirming ? "destructive" : "secondary"
                glyph: Theme.icons.trash
                text: row.item.kind === "cache"
                      ? qsTr("Clear")
                      : (row.confirming ? qsTr("Delete now") : qsTr("Uninstall"))
                tooltip: row.item.kind === "cache"
                         ? qsTr("Delete the cache. Dafin rebuilds what it needs.")
                         : (row.confirming ? qsTr("Press again to remove it from this computer")
                                           : qsTr("Remove it from this computer. You can install it again from Extras."))
                onClicked: {
                    if (row.item.kind === "cache") {
                        EditorState.preferences.clearCache()
                        return
                    }
                    if (!row.confirming) {
                        page.confirmId = row.item.id
                        confirmTimer.restart()
                        return
                    }
                    page.confirmId = ""
                    page.removeAddon(row.item)
                }
            }
        }

        Row {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.spacingSm
            visible: row.removing

            IconGlyph {
                id: removingGlyph
                anchors.verticalCenter: parent.verticalCenter
                glyph: Theme.icons.spinner
                iconSize: Theme.iconSizeMd
                iconColor: Theme.c.settingsRow.foregroundMuted

                RotationAnimator on rotation {
                    running: row.removing
                    loops: Animation.Infinite
                    from: 0
                    to: 360
                    duration: 900
                }
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Uninstalling…")
                color: Theme.c.settingsRow.foregroundMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: Theme.c.settingsRow.divider
        }
    }

    // The AI engine and every model kind the AI tools load; same list as the AI page's models list.
    readonly property var aiKinds: ["onnxruntime", "onnxruntime-ep", "whisper-model", "align-model",
                                    "vad-model", "diarize-model", "denoise-model", "sam2-model",
                                    "rvm-model", "restore-model", "tts-model", "face-model",
                                    "depth-model", "audio-tag-model", "audio-class-model", "object-model",
                                    "separation-model", "llm-model"]

    readonly property var categoryDefs: [
        { id: "addons", title: qsTr("Add-ons"), color: Theme.primary },
        { id: "ai", title: qsTr("AI models and engines"), color: Theme.clipEffect },
        { id: "linked", title: qsTr("Linked effect folders (converted copies)"), color: Theme.warning },
        { id: "downloads", title: qsTr("Downloads and library"), color: Theme.constructive },
        { id: "projects", title: qsTr("Projects and recovery"), color: Theme.clipAudio },
        { id: "cache", title: qsTr("Cache"), color: Theme.clipGraphic },
        { id: "other", title: qsTr("Other"), color: Theme.mutedForeground }
    ]

    // Only categories that hold something, with their totals.
    readonly property var categories: {
        const items = StorageUsage.items
        const out = []
        for (let i = 0; i < page.categoryDefs.length; ++i) {
            const def = page.categoryDefs[i]
            let bytes = 0
            let count = 0
            for (let j = 0; j < items.length; ++j) {
                if (items[j].category === def.id) {
                    bytes += Number(items[j].bytes || 0)
                    ++count
                }
            }
            if (count > 0)
                out.push({ id: def.id, title: def.title, color: def.color, bytes: bytes })
        }
        return out
    }

    // "" shows everything; a category id narrows the list to it.
    property string selectedCategory: ""
    readonly property var shownItems: {
        const items = StorageUsage.items
        const out = []
        for (let i = 0; i < items.length; ++i) {
            if (page.selectedCategory === "" || items[i].category === page.selectedCategory)
                out.push(items[i])
        }
        out.sort((a, b) => Number(b.bytes || 0) - Number(a.bytes || 0))
        return out
    }
    readonly property var selectedDef: {
        for (let i = 0; i < page.categoryDefs.length; ++i) {
            if (page.categoryDefs[i].id === page.selectedCategory)
                return page.categoryDefs[i]
        }
        return null
    }

    // The item whose bin was pressed once and now asks to be pressed again.
    property string confirmId: ""
    property string notice: ""

    function sizeText(bytes) {
        const text = DownloadFormat.formatBytes(Number(bytes || 0))
        return text.length > 0 ? text : qsTr("0 B")
    }

    function colorOf(categoryId) {
        for (let i = 0; i < page.categoryDefs.length; ++i) {
            if (page.categoryDefs[i].id === categoryId)
                return page.categoryDefs[i].color
        }
        return Theme.mutedForeground
    }

    function refresh() {
        const catalog = Addons.catalog
        const addons = []
        for (let i = 0; i < catalog.length; ++i) {
            const row = catalog[i]
            if (row.state !== "installed" && row.state !== "update-available")
                continue
            addons.push({
                id: row.id,
                name: row.name || row.id,
                category: page.isAi(row) ? "ai" : "addons",
                fallbackBytes: Number(row.installedSize || 0)
            })
        }
        const linked = []
        const folders = LinkedLibraries.folders
        for (let i = 0; i < folders.length; ++i)
            linked.push(folders[i].key)
        StorageUsage.refresh(addons, linked)
    }

    function kindsOf(row) {
        return row.kinds && row.kinds.length > 0 ? row.kinds : [row.kind]
    }
    function isAi(row) {
        return page.kindsOf(row).some(k => page.aiKinds.indexOf(k) >= 0)
    }
    function rowFor(addonId) {
        const catalog = Addons.catalog
        for (let i = 0; i < catalog.length; ++i) {
            if (catalog[i].id === addonId)
                return catalog[i]
        }
        return null
    }

    // The same guards as the AI page's models list: a model that is loaded, or an engine that is
    // running, is let go of first, or the delete waits until the tool has finished.
    function removeAddon(item) {
        const row = page.rowFor(item.addonId)
        if (!row) {
            Addons.uninstall(item.addonId)
            return
        }
        const kinds = page.kindsOf(row)
        const speech = kinds.indexOf("whisper-model") >= 0 || kinds.indexOf("align-model") >= 0
                       || kinds.indexOf("diarize-model") >= 0
        if (speech && !EditorState.ai.releaseSpeechModels()) {
            page.notice = qsTr("Speech recognition is still working. Delete it once it has finished.")
            return
        }
        if (kinds.indexOf("separation-model") >= 0 && !EditorState.vocals.releaseModel()) {
            page.notice = qsTr("The vocal remover is still working. Delete it once it has finished.")
            return
        }
        page.notice = (kinds.indexOf("onnxruntime") >= 0 || kinds.indexOf("onnxruntime-ep") >= 0)
                      ? qsTr("Restart Dafin to finish removing the AI engine.") : ""
        if (kinds.indexOf("llm-model") >= 0)
            LocalAi.uninstall(row.id)
        else
            Addons.uninstall(row.id)
    }

    // Several changes arrive in a burst (an uninstall, then the catalog, then the cache count);
    // one recount after they settle.
    Timer {
        id: recount
        interval: 700
        onTriggered: page.refresh()
    }
    Timer {
        id: confirmTimer
        interval: 4000
        onTriggered: page.confirmId = ""
    }
    Connections {
        target: Addons
        function onCatalogChanged() { recount.restart() }
    }
    Connections {
        target: LinkedLibraries
        function onFoldersChanged() { recount.restart() }
        function onScanFinished() { recount.restart() }
    }
    Connections {
        target: EditorState.preferences
        function onCacheSizeChanged() {
            if (!EditorState.preferences.cacheBusy)
                recount.restart()
        }
    }
    // A category that emptied (its last item was removed) cannot stay selected.
    onCategoriesChanged: {
        if (page.selectedCategory !== "" && !page.categories.some(c => c.id === page.selectedCategory))
            page.selectedCategory = ""
    }
    Component.onCompleted: page.refresh()

    Item {
        id: overview

        readonly property bool matches: page.query.length === 0
            || ("storage disk space size dafin uninstall delete remove bin add-ons models ai cache gb free up folder")
                   .indexOf(page.query) >= 0

        width: parent.width
        height: column.height

        Column {
            id: column
            width: parent.width
            spacing: Theme.spacingLg

            // The total, big, with a way to count again.
            Item {
                width: parent.width
                height: totalColumn.height

                Column {
                    id: totalColumn
                    anchors.left: parent.left
                    anchors.right: recountButton.left
                    anchors.rightMargin: Theme.spacingMd
                    spacing: Theme.spacingXs

                    Text {
                        width: parent.width
                        text: StorageUsage.ready ? page.sizeText(StorageUsage.totalBytes) : qsTr("Counting…")
                        color: Theme.c.settingsPage.foreground
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.c.settingsPage.titleSize
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Text {
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: StorageUsage.busy && StorageUsage.ready
                              ? qsTr("Used by Dafin on this computer. Updating…")
                              : qsTr("Used by Dafin on this computer: add-ons, AI models, downloads and cache. Your own videos and projects are not counted.")
                        color: Theme.c.settingsRow.foregroundMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeSm
                    }
                }

                ThemedButton {
                    id: recountButton
                    anchors.right: parent.right
                    anchors.top: parent.top
                    variant: "secondary"
                    glyph: Theme.icons.refresh
                    text: qsTr("Recalculate")
                    enabled: !StorageUsage.busy
                    tooltip: qsTr("Count again, in case you changed something outside Dafin")
                    onClicked: page.refresh()
                }
            }

            // The bar: one segment per category, as wide as its share of the total.
            Rectangle {
                id: bar
                width: parent.width
                height: 16
                radius: Theme.radiusSm
                color: Theme.sliderTrack
                clip: true
                visible: StorageUsage.ready && StorageUsage.totalBytes > 0
                Accessible.role: Accessible.Graphic
                Accessible.name: qsTr("Storage used by Dafin, by category")

                Row {
                    anchors.fill: parent
                    spacing: 1

                    Repeater {
                        model: page.categories

                        delegate: Rectangle {
                            id: segment

                            required property var modelData

                            width: Math.max(3, bar.width * Number(segment.modelData.bytes) / Math.max(1, StorageUsage.totalBytes))
                            height: bar.height
                            color: segment.modelData.color
                            opacity: page.selectedCategory === "" || page.selectedCategory === segment.modelData.id ? 1 : 0.35
                        }
                    }
                }
            }

            // What takes the room. Pressing a line narrows the list below to it; again shows all.
            Column {
                width: parent.width
                spacing: Theme.spacingXs
                visible: StorageUsage.ready

                Repeater {
                    model: page.categories

                    delegate: Rectangle {
                        id: categoryLine

                        required property var modelData
                        readonly property bool selected: page.selectedCategory === categoryLine.modelData.id

                        width: parent.width
                        height: Theme.controlHeight
                        radius: Theme.radiusSm
                        color: lineMouse.containsMouse ? Theme.c.settingsPane.hoverBackground : "transparent"
                        border.width: categoryLine.selected ? 2 : 0
                        border.color: Theme.focusRing
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("%1, %2").arg(categoryLine.modelData.title).arg(page.sizeText(categoryLine.modelData.bytes))

                        Rectangle {
                            id: dash
                            anchors.left: parent.left
                            anchors.leftMargin: Theme.spacingMd
                            anchors.verticalCenter: parent.verticalCenter
                            width: 14
                            height: 4
                            radius: 2
                            color: categoryLine.modelData.color
                        }
                        Text {
                            anchors.left: dash.right
                            anchors.leftMargin: Theme.spacingMd
                            anchors.right: lineSize.left
                            anchors.rightMargin: Theme.spacingMd
                            anchors.verticalCenter: parent.verticalCenter
                            text: categoryLine.modelData.title
                            color: Theme.c.settingsRow.foreground
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeBase
                            elide: Text.ElideRight
                        }
                        Text {
                            id: lineSize
                            anchors.right: parent.right
                            anchors.rightMargin: Theme.spacingMd
                            anchors.verticalCenter: parent.verticalCenter
                            text: page.sizeText(categoryLine.modelData.bytes)
                            color: Theme.c.settingsRow.foregroundMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeSm
                        }
                        MouseArea {
                            id: lineMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: page.selectedCategory = categoryLine.selected ? "" : categoryLine.modelData.id
                        }
                    }
                }
            }

            Text {
                width: parent.width
                visible: page.notice.length > 0
                wrapMode: Text.WordWrap
                text: page.notice
                color: Theme.warning
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
            }
        }
    }

    SettingsGroupHeader {
        text: page.selectedDef ? page.selectedDef.title : qsTr("Everything Dafin keeps")
        query: page.query
        available: StorageUsage.ready
    }

    // One line per thing: name and what it is, its size, then a folder button (opens it) and/or a
    // bin (removes it).
    Column {
        id: itemList
        width: parent.width
        visible: page.query.length === 0

        Repeater {
            model: page.shownItems

            delegate: StorageRow {
                required property var modelData

                item: modelData
                width: itemList.width
            }
        }

        Text {
            width: parent.width
            visible: StorageUsage.ready && page.shownItems.length === 0
            topPadding: Theme.spacingMd
            text: qsTr("Nothing here yet.")
            color: Theme.c.settingsRow.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
        }
    }

    SettingsGroupHeader {
        text: qsTr("Linked folders on your disk")
        query: page.query
        available: StorageUsage.external.length > 0
    }

    Column {
        id: externalList
        width: parent.width
        visible: page.query.length === 0 && StorageUsage.external.length > 0

        Text {
            width: parent.width
            bottomPadding: Theme.spacingSm
            wrapMode: Text.WordWrap
            text: qsTr("These folders stay where they are and are not counted above. Open one to delete what you don't need.")
            color: Theme.c.settingsRow.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }

        Repeater {
            model: StorageUsage.external

            delegate: StorageRow {
                required property var modelData

                item: modelData
                width: externalList.width
            }
        }
    }
}
