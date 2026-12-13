import QtQuick
import QtQuick.Controls.Basic
import Drift

// Online assets for one panel (Stickers, Audio, Stock Video, Titles). Filmora layout: sources on
// the left, the provider notice + search above a grid of large previews on the right. Results
// come from AssetSearchModel (all usable providers for the panel's kinds, interleaved, loaded a
// page at a time as the grid scrolls).
//
// Dafin: the user's own files lead the sidebar ("My Lotties" in Stickers, "My sounds" in Audio);
// imported .mogrt titles have no row and open the Titles grid. Files are dropped on the panel
// (OnlineSwitchTab) or picked with "Add files…".
Item {
    id: root

    // e.g. ["video", "image"], ["music", "sfx"], ["sticker"], ["title"], ["model3d"]
    property var kinds: ["video"]
    property bool allowLinks: true
    // Dafin: a browser pinned to one provider's bundled items (the Dafin section of Stickers): no
    // source sidebar, no links box, no provider notice, and nothing is fetched from the network.
    // `chips` = [{id, name}] groups of that provider, with "All" in front.
    property string onlyBundled: ""
    property var chips: []
    property string chipId: ""
    readonly property bool pinned: root.onlyBundled.length > 0
    // Dafin: online titles per row, the Titles panel's density choice (OnlineSwitchTab densityKey).
    property int titleColumns: 2
    // Dafin: cards per row for every other kind, 0 = as many as fit. Set by OnlineSwitchTab's
    // 1 2 3 4 control, or by this browser's own when it stands alone (Stock Media, 3D) and is
    // given a densityKey.
    property string densityKey: ""
    property int columns: density.columns
    property string searchText: ""
    // "<kind>" = everything of that kind, "<kind>|<providerId>" = one provider,
    // "<kind>|<providerId>|<group>" = one of the provider's own sub-categories (Dafin Sound Effects).
    // Dafin: a source with a section of its own (ProviderInfo::ownSection) uses "*" for the kind:
    // it shows every kind of this panel it has (NASA: videos and images together).
    property string activeCategory: ""
    // A chip under a sub-category ("" = all of it); cleared when the category changes.
    property string activeSub: ""
    onActiveCategoryChanged: {
        activeSub = ""
        favoritesOpen = false
    }

    // ─── Dafin: favorites of online stickers ────────────────────────────────────────────────
    // The tab whose favorites this browser's cards join: Stickers only ("" = no stars).
    readonly property string favoritesTab: root.kinds.length === 1 && root.kinds[0] === "sticker" ? "stickers" : ""
    readonly property string favoritesId: "__favorites__"
    // True while the Favorites list is open (a chip in the pinned Dafin section, a row in the
    // Online sidebar). The search is left as it was, so opening Favorites asks nothing of the
    // network; the cards of the list are drawn from their saved snapshots.
    property bool favoritesOpen: false
    // Favorites whose picture or animation could not be had this visit (removed at the source, a
    // dead link, no network): the list leaves them out. They stay saved and are tried again the
    // next time the list is opened.
    property var unavailableKeys: ({})
    property int unavailableTick: 0
    readonly property var savedFavorites: root.favoritesTab.length > 0 ? AssetGroups.onlineFavorites(root.favoritesTab) : []
    readonly property var shownFavorites: {
        void root.unavailableTick
        return root.savedFavorites.filter(e => !root.unavailableKeys[e.key])
    }
    onFavoritesOpenChanged: {
        if (!favoritesOpen)
            return
        root.unavailableKeys = ({})
        root.unavailableTick++
    }
    function markUnavailable(key) {
        if (root.unavailableKeys[key])
            return
        root.unavailableKeys[key] = true
        // Several cards can fail together (offline): one rebuild of the list for all of them.
        unavailableTimer.restart()
    }
    Timer {
        id: unavailableTimer
        interval: 150
        onTriggered: root.unavailableTick++
    }
    // ─── Dafin: folding the sticker categories away ─────────────────────────────────────────
    // Open until the user folds them; the choice is kept, and is one for the Dafin and Online
    // sections. Stickers only.
    readonly property string collapsedKey: "assets/stickers/categoriesCollapsed"
    property bool categoriesCollapsed: root.favoritesTab.length > 0
                                       && LayoutMemory.layoutNumber(root.collapsedKey, 0) > 0
    function setCategoriesCollapsed(on) {
        root.categoriesCollapsed = on
        LayoutMemory.setLayoutNumber(root.collapsedKey, on ? 1 : 0)
    }
    // The two sections are separate browsers: the one coming into view takes up the other's choice.
    onVisibleChanged: if (visible && root.favoritesTab.length > 0)
                          root.categoriesCollapsed = LayoutMemory.layoutNumber(root.collapsedKey, 0) > 0
    // What is selected, shown while the categories are folded.
    readonly property string selectedCategoryName: {
        if (root.favoritesOpen)
            return qsTr("Favorites")
        if (root.pinned) {
            const chip = root.chips.find(c => c.id === root.chipId)
            return chip ? chip.name : qsTr("All")
        }
        const row = root.sidebarModel.find(e => e.id === root.activeCategory)
        return row ? row.name : ""
    }
    // The card whose preview is playing: starting another one stops it.
    property string playingKey: ""
    readonly property var categories: sidebarModel
    // Dafin: a source Dafin can't search (LottieFiles): what to do instead, shown in its section.
    readonly property var activeProviderInfo: (void OnlineAssets.providers, root.activeProvider.length > 0
                                               ? OnlineAssets.provider(root.activeProvider) : ({}))
    readonly property string browseHint: activeProviderInfo.browseHint || ""

    signal added()

    readonly property string activeProvider: activeCategory.indexOf("|") > 0 ? activeCategory.split("|")[1] : ""
    readonly property string categoryHead: activeCategory.length > 0 && activeCategory !== root.favoritesId
                                           ? activeCategory.split("|")[0] : kinds[0]
    // Every kind the open row has here: one, or for an own-section source all of its kinds.
    readonly property var sourceKinds: {
        if (root.categoryHead !== "*")
            return [root.categoryHead]
        const p = OnlineAssets.provider(root.activeProvider)
        const mine = root.kinds.filter(k => (p.kinds || []).indexOf(k) >= 0)
        return mine.length > 0 ? mine : [root.kinds[0]]
    }
    // Dafin: All / Videos / Pictures, for a source that mixes both ("" = all). Kept while the
    // panel is open; a source with only one of the two is not affected by it.
    property string typeFilter: ""
    readonly property bool mixedTypes: root.sourceKinds.indexOf("video") >= 0 && root.sourceKinds.indexOf("image") >= 0
    // The kinds the grid searches.
    readonly property var searchKinds: root.mixedTypes && root.typeFilter.length > 0 ? [root.typeFilter] : root.sourceKinds
    readonly property string activeKind: searchKinds[0]
    readonly property string activeGroup: activeCategory.split("|").length > 2 ? activeCategory.split("|")[2] : ""
    // The selected sub-category's entry ({id, name, count, subs}) when there is one.
    readonly property var activeGroupInfo: {
        if (root.activeGroup.length === 0)
            return null
        for (const entry of root.sidebarModel) {
            if (entry.group === root.activeGroup && entry.provider === root.activeProvider)
                return entry.groupInfo
        }
        return null
    }

    readonly property var kindLabels: ({
        "video": qsTr("Stock video"), "music": qsTr("Music"), "sfx": qsTr("Sound effects"),
        "sticker": qsTr("Stickers"), "title": qsTr("Titles"), "image": qsTr("Stock photos"),
        "model3d": qsTr("3D models")
    })

    // ─── Dafin: filters (genre, mood, length, commercial use) ───────────────────────────────
    // {filterId: value}; "" / false = not set. Kept per panel while it is open.
    property var filterValues: ({})
    // The filters worth showing: those a source in view can apply.
    readonly property var shownFilters: {
        void OnlineAssets.providers
        if (root.pinned || root.showingUserFiles || root.favoritesOpen)
            return []
        const honoured = {}
        for (const k of root.searchKinds) {
            for (const p of OnlineAssets.providersFor(k)) {
                if (p.userLibrary)
                    continue
                const inView = root.activeProvider.length > 0 ? p.id === root.activeProvider : !p.ownSection
                if (inView)
                    for (const id of (p.filterIds || []))
                        honoured[id] = true
            }
        }
        return OnlineAssets.searchFilters(root.activeKind).filter(f => !!honoured[f.id])
    }
    // Only filters shown apply: a value left from another source does not hide this one's results.
    readonly property var effectiveFilters: {
        const out = {}
        for (const f of root.shownFilters) {
            if (root.filterValues[f.id])
                out[f.id] = root.filterValues[f.id]
        }
        return out
    }
    readonly property bool anyFilter: Object.keys(root.effectiveFilters).length > 0
    function setFilter(id, value) {
        const next = Object.assign({}, root.filterValues)
        next[id] = value
        root.filterValues = next
    }

    // ─── the user's own files ───────────────────────────────────────────────────────────────
    readonly property string userCollection: OnlineAssets.userCollectionForKinds(root.kinds)
    readonly property string userProvider: OnlineAssets.userCollectionProvider(root.userCollection)
    readonly property string userCollectionName: OnlineAssets.userCollectionName(root.userCollection)
    // Where those files are listed: their own row, or for titles the main grid.
    readonly property string userCategory: {
        if (root.userCollection === "titles")
            return "title"
        for (const entry of root.sidebarModel) {
            if (entry.provider === root.userProvider)
                return entry.id
        }
        return ""
    }
    readonly property bool showingUserFiles: root.userCollection.length > 0 && root.activeCategory === root.userCategory
                                             && !root.favoritesOpen
    readonly property int unsavedCount: (OnlineAssets.userLibraryRevision,
                                         root.userCollection.length > 0 ? OnlineAssets.unsavedUserItems(root.userCollection) : 0)
    readonly property int userItemCount: (OnlineAssets.userLibraryRevision,
                                          root.userCollection.length > 0 ? OnlineAssets.userItemCount(root.userCollection) : 0)

    function showUserFiles() {
        if (root.userCategory.length > 0) {
            root.searchText = ""
            root.activeCategory = root.userCategory
        }
    }
    function browseUserFiles() {
        const urls = FileDialogs.openFiles(root.userCollection === "titles" ? qsTr("Add Motion Graphics Templates")
                                                                           : qsTr("Add to %1").arg(root.userCollectionName),
                                           [OnlineAssets.userCollectionFilter(root.userCollection), qsTr("All Files (*)")])
        if (!urls || urls.length === 0)
            return
        const result = OnlineAssets.importUserFiles(root.userCollection, urls)
        if (result.added > 0 || result.duplicates > 0)
            root.showUserFiles()
    }

    // One .dafinlib file holds every saved Lottie, sound and title, for Dafin on another computer.
    function exportUserLibrary() {
        const day = new Date().toISOString().slice(0, 10)
        const url = FileDialogs.saveFile(qsTr("Export my library"), [OnlineAssets.userLibraryArchiveFilter()],
                                         qsTr("Dafin library %1").arg(day), ".dafinlib")
        if (url && url.toString().length > 0)
            OnlineAssets.exportUserLibrary(url)
    }
    function importUserLibrary() {
        const url = FileDialogs.openFile(qsTr("Import a Dafin library"),
                                         [OnlineAssets.userLibraryArchiveFilter(), qsTr("All Files (*)")])
        if (!url || url.toString().length === 0)
            return
        const result = OnlineAssets.importUserLibrary(url)
        if (result.count > 0)
            root.showUserFiles()
    }

    // Sidebar entries: the user's own collection first, then for each kind "All <kind>" and one
    // row per provider.
    readonly property var sidebarModel: {
        void OnlineAssets.providers
        const out = []
        // Dafin: ⭐ Favorites leads the sidebar of a tab that has them (Stickers).
        if (root.favoritesTab.length > 0)
            out.push({ id: root.favoritesId, name: qsTr("Favorites"), heading: "", provider: "",
                       locked: false, favorites: true })
        for (const k of root.kinds) {
            for (const p of OnlineAssets.providersFor(k)) {
                if (p.userLibrary && p.ownSidebarEntry)
                    out.push({ id: k + "|" + p.id, name: p.name, heading: "", provider: p.id,
                               locked: false, state: p.state, user: true })
            }
        }
        if (out.length > 0)
            out.push({ id: "", name: "", heading: "", provider: "", locked: false, separator: true })
        const own = []
        for (const k of root.kinds) {
            out.push({ id: k, name: qsTr("All %1").arg((root.kindLabels[k] || k).toLowerCase()), heading: root.kindLabels[k] || k,
                       locked: false, provider: "" })
            for (const p of OnlineAssets.providersFor(k)) {
                if (p.userLibrary)
                    continue
                if (p.ownSection) {
                    if (!own.some(o => o.id === p.id))
                        own.push(p)
                    continue
                }
                out.push({ id: k + "|" + p.id, name: p.name, heading: "", provider: p.id,
                           locked: p.requiresAccount && p.state !== "connected", state: p.state })
                // Dafin: the source's own sub-categories, indented under its row.
                for (const c of (p.categories || []))
                    out.push({ id: k + "|" + p.id + "|" + c.id, name: c.name, heading: "", provider: p.id,
                               locked: false, group: c.id, groupInfo: c, count: c.count || 0 })
            }
        }
        // Dafin: sources with a section of their own, each under a divider, never in "All …".
        for (const p of own) {
            out.push({ id: "", name: "", heading: "", provider: "", locked: false, separator: true })
            out.push({ id: "*|" + p.id, name: p.name, heading: "", provider: p.id, section: true,
                       locked: p.requiresAccount && p.state !== "connected", state: p.state })
            for (const c of (p.categories || []))
                out.push({ id: "*|" + p.id + "|" + c.id, name: c.name, heading: "", provider: p.id,
                           locked: false, group: c.id, groupInfo: c, count: c.count || 0 })
        }
        return out
    }

    AssetSearchModel {
        id: results
        kinds: root.searchKinds
        providerId: root.activeProvider
        filters: root.effectiveFilters
        category: root.pinned ? "bundled" + (root.chipId.length > 0 ? "/" + root.chipId : "")
                              : root.activeGroup.length > 0 ? root.activeGroup + (root.activeSub.length > 0 ? "/" + root.activeSub : "") : ""
        query: root.searchText.trim()
        pageSize: root.activeKind === "sticker" ? 40 : root.activeKind === "model3d" ? 24 : 30
    }

    Component.onCompleted: {
        if (!activeCategory)
            activeCategory = root.pinned ? kinds[0] + "|" + root.onlyBundled : kinds[0]
    }

    // ─── left: sources ──────────────────────────────────────────────────────────────────────
    Rectangle {
        id: sidebar
        visible: !root.pinned
        width: root.pinned ? 0 : root.categoriesCollapsed ? 32 : Math.min(176, Math.max(130, root.width * 0.3))
        height: parent.height
        color: Theme.panelBackground

        // Dafin: the title of the categories and the button that folds them (Stickers).
        Item {
            id: sidebarHeader
            visible: root.favoritesTab.length > 0
            width: parent.width
            height: visible ? 30 : 0

            Text {
                visible: !root.categoriesCollapsed
                anchors.left: parent.left
                anchors.leftMargin: Theme.spacingMd
                anchors.right: foldButton.left
                anchors.verticalCenter: parent.verticalCenter
                elide: Text.ElideRight
                text: qsTr("Categories")
                color: Theme.mutedForeground
                font.pixelSize: Theme.fontSizeXs
                font.capitalization: Font.AllUppercase
            }
            IconButton {
                id: foldButton
                anchors.right: parent.right
                anchors.rightMargin: root.categoriesCollapsed ? (parent.width - width) / 2 : 4
                anchors.verticalCenter: parent.verticalCenter
                variant: "ghost"
                buttonSize: 24
                glyph: root.categoriesCollapsed ? Theme.icons.chevronsRight : Theme.icons.chevronsLeft
                tooltip: root.categoriesCollapsed ? qsTr("Show categories") : qsTr("Hide categories")
                onClicked: root.setCategoriesCollapsed(!root.categoriesCollapsed)
            }
        }

        // Dafin: the folded strip names the selection; a click anywhere on it opens the list.
        Item {
            visible: root.categoriesCollapsed
            anchors.top: sidebarHeader.bottom
            anchors.bottom: parent.bottom
            width: parent.width

            Text {
                anchors.centerIn: parent
                rotation: -90
                width: parent.height - Theme.spacingMd * 2
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: root.selectedCategoryName
                color: Theme.primary
                font.pixelSize: Theme.fontSizeSm
            }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: root.setCategoriesCollapsed(false) }
        }

        ListView {
            visible: !root.categoriesCollapsed
            anchors.fill: parent
            anchors.topMargin: sidebarHeader.height + Theme.spacingSm
            anchors.bottomMargin: manageLink.height + Theme.spacingSm
            clip: true
            model: root.sidebarModel
            boundsBehavior: Flickable.StopAtBounds
            delegate: Column {
                id: entry
                required property var modelData
                width: ListView.view.width

                // Between the user's own collection and the online sources.
                Item {
                    visible: !!entry.modelData.separator
                    width: entry.width
                    height: visible ? Theme.spacingSm * 2 + 1 : 0
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        x: Theme.spacingMd
                        width: parent.width - Theme.spacingMd * 2
                        height: 1
                        color: Theme.panelBorder
                    }
                }
                Text {
                    visible: entry.modelData.heading.length > 0 && root.kinds.length > 1
                    leftPadding: Theme.spacingMd
                    topPadding: Theme.spacingSm
                    bottomPadding: 2
                    text: entry.modelData.heading
                    color: Theme.mutedForeground
                    font.pixelSize: Theme.fontSizeXs
                    font.capitalization: Font.AllUppercase
                }
                Rectangle {
                    readonly property bool selected: entry.modelData.favorites ? root.favoritesOpen
                                                     : !root.favoritesOpen && root.activeCategory === entry.modelData.id
                    visible: !entry.modelData.separator
                    x: Theme.spacingSm
                    width: entry.width - Theme.spacingSm * 2
                    height: visible ? (entry.modelData.group ? 26 : 30) : 0
                    radius: Theme.radiusSm
                    color: selected ? Theme.panelAccent : (rowHover.hovered ? Theme.c.assetsPanel.optionBackgroundHover : "transparent")

                    IconGlyph {
                        id: userGlyph
                        visible: !!entry.modelData.user || !!entry.modelData.favorites
                        anchors.verticalCenter: parent.verticalCenter
                        x: Theme.spacingMd
                        glyph: entry.modelData.favorites ? Theme.icons.star : Theme.icons.folder
                        iconSize: 13
                        iconColor: parent.selected ? Theme.primary : Theme.mutedForeground
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        x: entry.modelData.user || entry.modelData.favorites ? Theme.spacingMd + userGlyph.width + 6
                                                : entry.modelData.group ? Theme.spacingLg * 2
                                                : entry.modelData.provider && !entry.modelData.section ? Theme.spacingLg : Theme.spacingMd
                        width: parent.width - x - (entry.modelData.group ? subCount.implicitWidth + 10 : 22)
                        elide: Text.ElideRight
                        text: entry.modelData.name
                        color: parent.selected ? Theme.primary : entry.modelData.locked ? Theme.mutedForeground : Theme.panelForeground
                        font.pixelSize: entry.modelData.group ? Theme.fontSizeSm : Theme.fontSizeBase
                        font.weight: entry.modelData.provider && !entry.modelData.user && !entry.modelData.section && !entry.modelData.favorites ? Font.Normal : Font.DemiBold
                    }
                    // How many effects a sub-category holds.
                    Text {
                        id: subCount
                        visible: !!entry.modelData.group
                        anchors.right: parent.right
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        text: entry.modelData.count || ""
                        color: Theme.mutedForeground
                        font.pixelSize: Theme.fontSizeXs
                    }
                    // Files waiting to be saved.
                    Rectangle {
                        visible: !!entry.modelData.user && root.unsavedCount > 0
                        anchors.right: parent.right
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.max(16, unsavedCountText.implicitWidth + 8)
                        height: 16
                        radius: 8
                        color: "#b9770e"
                        Text {
                            id: unsavedCountText
                            anchors.centerIn: parent
                            text: root.unsavedCount
                            color: "white"
                            font.pixelSize: Theme.fontSizeXs
                        }
                    }
                    IconGlyph {
                        visible: entry.modelData.locked || entry.modelData.state === "expired"
                        anchors.right: parent.right
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        glyph: Theme.icons.lock
                        iconSize: 12
                        iconColor: entry.modelData.state === "expired" ? "#e67e22" : Theme.mutedForeground
                    }
                    HoverHandler { id: rowHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler {
                        onTapped: {
                            if (entry.modelData.locked)
                                ShellBridge.main.openSettings("assetproviders")
                            else if (entry.modelData.favorites)
                                root.favoritesOpen = true
                            else {
                                root.favoritesOpen = false
                                root.activeCategory = entry.modelData.id
                            }
                        }
                    }
                    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
                    // panel and most never show. visible is bound after creation so the reveal delay still applies.
                    Loader {
                        id: tipLoader
                        visible: false
                        readonly property bool want: rowHover.hovered && entry.modelData.locked
                        property bool made: false
                        onWantChanged: if (want) made = true
                        active: made || want
                        sourceComponent: Component {
                            ThemedToolTip {
                                parent: tipLoader.parent
                                text: qsTr("Connect %1 in Settings to browse it here.").arg(entry.modelData.name)
                                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
                            }
                        }
                    }
                }
            }
        }

        Text {
            id: manageLink
            visible: !root.categoriesCollapsed
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: Theme.spacingMd
            textFormat: Text.StyledText
            linkColor: Theme.primary
            font.pixelSize: Theme.fontSizeSm
            text: "<a href=\"#\">" + qsTr("Manage providers") + "</a>"
            onLinkActivated: ShellBridge.main.openSettings("assetproviders")
            HoverHandler { cursorShape: Qt.PointingHandCursor }
        }

        Rectangle {
            anchors.right: parent.right
            width: 1
            height: parent.height
            color: Theme.panelBorder
        }
    }

    // ─── right: notice, search, grid ────────────────────────────────────────────────────────
    Item {
        id: main
        anchors.left: sidebar.right
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.margins: Theme.spacingSm

        Column {
            id: header
            width: parent.width
            spacing: Theme.spacingXs

            AssetProvidersNotice { width: parent.width; visible: !root.pinned && !root.favoritesOpen; height: visible ? implicitHeight : 0 }

            AssetSearchBar {
                visible: root.browseHint.length === 0 && !root.favoritesOpen
                height: visible ? implicitHeight : 0
                width: parent.width
                placeholderText: qsTr("Search %1").arg((root.kindLabels[root.activeKind] || "").toLowerCase())
                text: root.searchText
                onTextChanged: root.searchText = text

                // Dafin: in the search bar's empty end, only when this browser is not inside a tab
                // that already has one in its header.
                AssetDensityControl {
                    id: density
                    visible: root.densityKey.length > 0
                    key: root.densityKey
                }
            }

            Row {
                // Not for the built-in sound effects: they are already here.
                visible: root.allowLinks && !root.pinned && !root.favoritesOpen && root.activeProvider !== "dafin-sfx"
                width: parent.width
                spacing: Theme.spacingXs
                ThemedTextField {
                    id: linkField
                    width: parent.width - addLink.width - parent.spacing
                    placeholderText: root.activeKind === "sticker" ? qsTr("Paste a Lottie JSON link…")
                                                                   : qsTr("Paste a direct file link…")
                    onAccepted: addLink.clicked()
                }
                ThemedButton {
                    id: addLink
                    variant: "secondary"
                    glyph: Theme.icons.download
                    tooltip: root.activeKind === "sticker" ? qsTr("Download the link, add it to Media and keep it in My Lotties")
                                                           : qsTr("Download the link and add it to Media")
                    enabled: linkField.text.trim().length > 0
                    onClicked: {
                        if (OnlineAssets.importLink(linkField.text))
                            linkField.text = ""
                    }
                }
            }

            // Dafin: folds the chips below away (Stickers); folded, it names the selected one.
            ThemedButton {
                visible: root.pinned && root.favoritesTab.length > 0 && root.chips.length > 0
                height: visible ? implicitHeight : 0
                variant: "ghost"
                glyph: root.categoriesCollapsed ? Theme.icons.chevronRight : Theme.icons.chevronDown
                text: root.categoriesCollapsed ? qsTr("Categories: %1").arg(root.selectedCategoryName)
                                               : qsTr("Categories")
                tooltip: root.categoriesCollapsed ? qsTr("Show categories") : qsTr("Hide categories")
                onClicked: root.setCategoriesCollapsed(!root.categoriesCollapsed)
            }

            // Dafin: the groups of the pinned provider (Arrows, Circles…), "All" first and open.
            Flow {
                visible: root.pinned && root.chips.length > 0 && !root.categoriesCollapsed
                width: parent.width
                spacing: Theme.spacingXs
                Repeater {
                    // Dafin: ⭐ Favorites first (stickers you starred, from any source), then All.
                    model: root.pinned ? (root.favoritesTab.length > 0 ? [{ id: root.favoritesId, name: qsTr("Favorites"), star: true }] : [])
                                           .concat([{ id: "", name: qsTr("All") }]).concat(root.chips) : []
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool selected: modelData.star ? root.favoritesOpen
                                                         : !root.favoritesOpen && root.chipId === modelData.id
                        width: pinnedChipRow.implicitWidth + Theme.spacingMd * 2
                        height: 24
                        radius: 12
                        color: selected ? Theme.panelAccent : (pinnedChipHover.hovered ? Theme.c.assetsPanel.optionBackgroundHover : "transparent")
                        border.width: 1
                        border.color: selected ? Theme.primary : Theme.panelBorder
                        Row {
                            id: pinnedChipRow
                            anchors.centerIn: parent
                            spacing: 4
                            IconGlyph {
                                visible: !!parent.parent.modelData.star
                                anchors.verticalCenter: parent.verticalCenter
                                glyph: Theme.icons.star
                                iconSize: 11
                                iconColor: parent.parent.selected ? Theme.primary : Theme.panelForeground
                            }
                            Text {
                                id: pinnedChipLabel
                                anchors.verticalCenter: parent.verticalCenter
                                text: parent.parent.modelData.name
                                color: parent.parent.selected ? Theme.primary : Theme.panelForeground
                                font.pixelSize: Theme.fontSizeXs
                            }
                        }
                        HoverHandler { id: pinnedChipHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler {
                            onTapped: {
                                if (parent.modelData.star) {
                                    root.favoritesOpen = true
                                } else {
                                    root.favoritesOpen = false
                                    root.chipId = parent.modelData.id
                                }
                            }
                        }
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: modelData.name
                        Accessible.checked: selected
                    }
                }
            }

            // Dafin: the finer kinds inside a sub-category (Air & Soft, Reverse & Build…).
            Flow {
                visible: !root.favoritesOpen && !!root.activeGroupInfo && (root.activeGroupInfo.subs || []).length > 1
                width: parent.width
                spacing: Theme.spacingXs
                Repeater {
                    model: root.activeGroupInfo ? [{ id: "", name: qsTr("All"), count: root.activeGroupInfo.count }]
                                                  .concat(root.activeGroupInfo.subs || []) : []
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool selected: root.activeSub === modelData.id
                        width: chipLabel.implicitWidth + Theme.spacingMd * 2
                        height: 24
                        radius: 12
                        color: selected ? Theme.panelAccent : (chipHover.hovered ? Theme.c.assetsPanel.optionBackgroundHover : "transparent")
                        border.width: 1
                        border.color: selected ? Theme.primary : Theme.panelBorder
                        Text {
                            id: chipLabel
                            anchors.centerIn: parent
                            text: parent.modelData.name
                            color: parent.selected ? Theme.primary : Theme.panelForeground
                            font.pixelSize: Theme.fontSizeXs
                        }
                        HoverHandler { id: chipHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: root.activeSub = parent.modelData.id }
                        // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
                        // panel and most never show. visible is bound after creation so the reveal delay still applies.
                        Loader {
                            id: tipLoader2
                            visible: false
                            readonly property bool want: chipHover.hovered && (parent.modelData.count || 0) > 0
                            property bool made: false
                            onWantChanged: if (want) made = true
                            active: made || want
                            sourceComponent: Component {
                                ThemedToolTip {
                                    parent: tipLoader2.parent
                                    text: qsTr("%n sound(s)", "", parent.modelData.count || 0)
                                    Component.onCompleted: visible = Qt.binding(() => tipLoader2.want)
                                }
                            }
                        }
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: modelData.name
                        Accessible.checked: selected
                    }
                }
            }

            // Dafin: the file type (for a source with videos and pictures), then the filters for
            // the sources in view (Genre, Mood, Length, Commercial use OK).
            Flow {
                id: filterBar
                readonly property bool typed: root.mixedTypes && !root.favoritesOpen
                visible: typed || root.shownFilters.length > 0
                width: parent.width
                spacing: Theme.spacingXs
                Repeater {
                    model: filterBar.typed ? [{ id: "", name: qsTr("All") }, { id: "video", name: qsTr("Videos") },
                                              { id: "image", name: qsTr("Pictures") }] : []
                    delegate: ThemedChip {
                        required property var modelData
                        variant: "outline"
                        chipHeight: Theme.controlHeightSm
                        text: modelData.name
                        selected: root.typeFilter === modelData.id
                        onClicked: root.typeFilter = modelData.id
                    }
                }
                Repeater {
                    model: root.shownFilters
                    delegate: Item {
                        id: filterCell
                        required property var modelData
                        readonly property bool toggle: modelData.type === "toggle"
                        width: toggle ? toggleChip.implicitWidth : Math.min(150, Math.max(104, filterBox.widestContentWidth))
                        height: Theme.controlHeightSm
                        ThemedChip {
                            id: toggleChip
                            visible: filterCell.toggle
                            variant: "outline"
                            chipHeight: Theme.controlHeightSm
                            text: filterCell.modelData.name
                            selected: !!root.filterValues[filterCell.modelData.id]
                            onClicked: root.setFilter(filterCell.modelData.id, !selected)
                        }
                        ThemedComboBox {
                            id: filterBox
                            visible: !filterCell.toggle
                            anchors.fill: parent
                            textRole: "name"
                            valueRole: "id"
                            // "Genre: any" first, then the options.
                            model: filterCell.toggle ? [] : [{ id: "", name: qsTr("%1: any").arg(filterCell.modelData.name) }]
                                                            .concat(filterCell.modelData.options || [])
                            currentIndex: Math.max(0, indexOfValue(root.filterValues[filterCell.modelData.id] || ""))
                            onActivated: (index) => root.setFilter(filterCell.modelData.id, valueAt(index))
                            // A pick breaks the binding above; "Clear filters" must still reset it.
                            Connections {
                                target: root
                                function onFilterValuesChanged() {
                                    filterBox.currentIndex = Math.max(0, filterBox.indexOfValue(root.filterValues[filterCell.modelData.id] || ""))
                                }
                            }
                        }
                    }
                }
                ThemedButton {
                    visible: root.anyFilter
                    variant: "ghost"
                    text: qsTr("Clear filters")
                    onClicked: root.filterValues = ({})
                }
            }

            // The user's own files: add more, keep the ones dropped this session.
            Flow {
                visible: root.showingUserFiles
                width: parent.width
                spacing: Theme.spacingXs
                ThemedButton {
                    variant: "secondary"
                    glyph: Theme.icons.folderInput
                    text: root.userCollection === "titles" ? qsTr("Add .mogrt…") : qsTr("Add files…")
                    tooltip: root.userCollection === "lotties" ? qsTr("Add Lottie animations (.json, .lottie) from your computer")
                           : root.userCollection === "sounds" ? qsTr("Add audio files from your computer")
                           : qsTr("Add Motion Graphics Templates (.mogrt) from your computer")
                    onClicked: root.browseUserFiles()
                }
                ThemedButton {
                    visible: root.unsavedCount > 0
                    variant: "primary"
                    glyph: Theme.icons.save
                    text: qsTr("Save all (%1)").arg(root.unsavedCount)
                    tooltip: qsTr("Keep every file added this session until you delete it")
                    onClicked: OnlineAssets.saveAllUserItems(root.userCollection)
                }
                // Moving everything saved (Lotties, sounds and titles together) to another computer.
                ThemedButton {
                    id: transferButton
                    variant: "secondary"
                    glyph: Theme.icons.package
                    tooltip: qsTr("Export your saved Lotties, sounds and titles to one file, or import one from another computer")
                    onClicked: transferMenu.popup(0, transferButton.height + Theme.spacingXs)

                    ThemedContextMenu {
                        id: transferMenu
                        implicitWidth: 240
                        ThemedMenuItem {
                            text: qsTr("Export my library…")
                            icon.name: Theme.icons.folderOutput
                            enabled: (OnlineAssets.userLibraryRevision, OnlineAssets.savedUserItemCount() > 0)
                            onTriggered: root.exportUserLibrary()
                        }
                        ThemedMenuItem {
                            text: qsTr("Import a library…")
                            icon.name: Theme.icons.folderInput
                            onTriggered: root.importUserLibrary()
                        }
                    }
                }
            }
            // How to add them is the tab's footer (OnlineSwitchTab); this is what happens to them.
            Text {
                visible: root.showingUserFiles && (root.userCollection !== "titles" ? root.unsavedCount > 0
                                                                                    : root.userItemCount > 0)
                width: parent.width
                wrapMode: Text.WordWrap
                color: Theme.mutedForeground
                font.pixelSize: Theme.fontSizeXs
                text: root.userCollection === "titles"
                      ? qsTr("Click a template or drag it onto the timeline; its text and other controls stay editable in Properties › Template. The animation needs the free MOGRT Converter. Unsaved templates leave this list when Dafin closes; titles already on the timeline keep working.")
                      : qsTr("Files you don't save are removed when Dafin closes.")
            }

            // Attribution the providers' terms ask for, for the sources shown right now.
            Flow {
                width: parent.width
                spacing: Theme.spacingSm
                Repeater {
                    model: root.favoritesOpen ? [] : results.sources.filter(s => !s.locked && s.attributionText
                                                       && (root.activeProvider === "" ? !s.ownSection : root.activeProvider === s.id))
                    delegate: Text {
                        required property var modelData
                        textFormat: Text.StyledText
                        linkColor: Theme.mutedForeground
                        color: Theme.mutedForeground
                        font.pixelSize: Theme.fontSizeXs
                        text: "<a href=\"" + modelData.attributionUrl + "\">" + modelData.attributionText + "</a>"
                        onLinkActivated: (link) => OnlineAssets.openExternal(link)
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                    }
                }
            }

            // Problems from this round (rate limits, outages, expired sign-ins), one line each.
            Repeater {
                model: root.favoritesOpen ? [] : results.problems.filter(p => p.code !== "authRequired")
                delegate: Rectangle {
                    required property var modelData
                    width: header.width
                    height: problemText.implicitHeight + 8
                    radius: Theme.radiusSm
                    color: modelData.code === "authExpired" ? "#33e67e22" : "#22c0392b"
                    Text {
                        id: problemText
                        anchors.left: parent.left
                        anchors.right: retry.left
                        anchors.margins: 6
                        anchors.verticalCenter: parent.verticalCenter
                        wrapMode: Text.WordWrap
                        color: Theme.panelForeground
                        font.pixelSize: Theme.fontSizeXs
                        text: parent.modelData.message
                    }
                    ThemedButton {
                        id: retry
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        variant: "ghost"
                        text: parent.modelData.code === "authExpired" ? qsTr("Reconnect") : qsTr("Retry")
                        onClicked: {
                            if (parent.modelData.code === "authExpired")
                                ShellBridge.main.openSettings("assetproviders")
                            else
                                results.refresh()
                        }
                    }
                }
            }
        }

        GridView {
            id: grid
            anchors.top: header.bottom
            anchors.topMargin: Theme.spacingSm
            anchors.bottom: parent.bottom
            width: parent.width
            visible: !root.favoritesOpen
            clip: true
            model: results
            boundsBehavior: Flickable.StopAtBounds
            cacheBuffer: 300
            ScrollBar.vertical: AppScrollBar {}

            readonly property bool audio: root.activeKind === "music" || root.activeKind === "sfx"
            readonly property real minCell: root.activeKind === "sticker" ? 104 : audio ? 230 : root.activeKind === "model3d" ? 132 : 156
            readonly property int columns: root.activeKind === "title" ? Math.max(1, root.titleColumns)
                                                                  : root.columns > 0 ? root.columns : Math.max(1, Math.floor(width / minCell))
            readonly property real aspect: root.activeKind === "sticker" || root.activeKind === "model3d" ? 1.0 : audio ? 0.42 : 9 / 16
            cellWidth: Math.floor(width / columns)
            cellHeight: Math.round((cellWidth - Theme.spacingSm) * aspect) + 44

            delegate: Item {
                required property var item
                required property string thumbnail
                width: grid.cellWidth
                height: grid.cellHeight
                OnlineAssetCard {
                    item: parent.item
                    thumbnail: parent.thumbnail
                    cardWidth: grid.cellWidth - Theme.spacingSm
                    favoritesTab: root.favoritesTab
                    playingKey: root.playingKey
                    onPreviewStarted: (key) => root.playingKey = key
                    onAdded: root.added()
                    onDeleteRequested: (item) => deleteDialog.openFor(item)
                }
            }

            onContentYChanged: {
                if (contentHeight - contentY - height < cellHeight * 2)
                    results.loadMore()
            }
            onHeightChanged: if (contentHeight < height) results.loadMore()

            footer: Item {
                width: grid.width
                height: results.loading ? 44 : 0
                CircularProgress {
                    anchors.centerIn: parent
                    visible: results.loading
                    indeterminate: true
                    size: 22
                }
            }
        }

        // ─── Dafin: Favorites. Cards come from the saved snapshots, not from a search; one whose
        //     picture or animation can't be had leaves the list (markUnavailable) instead of
        //     showing an empty box or an error. ───
        GridView {
            id: favGrid
            anchors.top: header.bottom
            anchors.topMargin: Theme.spacingSm
            anchors.bottom: parent.bottom
            width: parent.width
            visible: root.favoritesOpen && root.shownFavorites.length > 0
            clip: true
            model: root.favoritesOpen ? root.shownFavorites : []
            boundsBehavior: Flickable.StopAtBounds
            cacheBuffer: 300
            ScrollBar.vertical: AppScrollBar {}

            readonly property int columns: Math.max(1, Math.floor(width / 104))
            cellWidth: Math.floor(width / columns)
            cellHeight: Math.round((cellWidth - Theme.spacingSm) * 1.0) + 44

            delegate: Item {
                required property var modelData
                width: favGrid.cellWidth
                height: favGrid.cellHeight
                OnlineAssetCard {
                    item: parent.modelData.item
                    thumbnail: parent.modelData.thumbnail
                    cardWidth: favGrid.cellWidth - Theme.spacingSm
                    favoritesTab: root.favoritesTab
                    inFavorites: true
                    playingKey: root.playingKey
                    onPreviewStarted: (key) => root.playingKey = key
                    onAdded: root.added()
                    onUnavailable: (key) => root.markUnavailable(key)
                }
            }
        }
        Column {
            anchors.centerIn: favGrid
            width: favGrid.width * 0.85
            spacing: Theme.spacingSm
            visible: root.favoritesOpen && root.shownFavorites.length === 0

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                color: Theme.mutedForeground
                font.pixelSize: Theme.fontSizeBase
                text: root.savedFavorites.length > 0
                      ? qsTr("None of your favorite stickers can be loaded right now. They come back when their source answers again.")
                      : qsTr("No favorites yet. Star a sticker to keep it here.")
            }
        }

        // Empty states
        Column {
            anchors.centerIn: grid
            width: grid.width * 0.85
            spacing: Theme.spacingSm
            visible: !root.favoritesOpen && !results.loading && results.count === 0

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                color: Theme.mutedForeground
                font.pixelSize: Theme.fontSizeBase
                text: {
                    const locked = results.problems.filter(p => p.code === "authRequired")
                    const failed = results.problems.filter(p => p.code !== "authRequired")
                    if (failed.some(p => p.code === "offline"))
                        return qsTr("You're offline. Check your internet connection and try again.")
                    if (failed.length > 0)
                        return qsTr("The sources couldn't answer right now.")
                    if (locked.length > 0 && results.sources.every(s => s.locked))
                        return qsTr("Connect a free account to browse here: %1.").arg(locked.map(p => p.name).join(", "))
                    if (root.searchText.trim().length > 0)
                        return qsTr("Nothing found for \"%1\".").arg(root.searchText.trim())
                    if (root.anyFilter)
                        return qsTr("Nothing matches these filters.")
                    if (root.showingUserFiles && root.userCollection === "lotties")
                        return qsTr("No Lotties yet. Drag .json or .lottie animations here, or click Add files.")
                    if (root.showingUserFiles && root.userCollection === "sounds")
                        return qsTr("No sounds yet. Drag audio files here, or click Add files.")
                    if (root.browseHint.length > 0)
                        return root.browseHint
                    return qsTr("Nothing here yet.")
                }
            }
            ThemedButton {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: root.browseHint.length > 0 && results.problems.length === 0
                variant: "primary"
                glyph: Theme.icons.externalLink
                text: qsTr("Open %1").arg(root.activeProviderInfo.name || "")
                onClicked: OnlineAssets.openExternal(root.activeProviderInfo.homepage || "")
            }
            ThemedButton {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: root.showingUserFiles && root.userCollection !== "titles" && results.problems.length === 0
                         && root.searchText.trim().length === 0
                variant: "primary"
                glyph: Theme.icons.folderInput
                text: qsTr("Add files…")
                onClicked: root.browseUserFiles()
            }
            ThemedButton {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: results.problems.length > 0
                variant: "secondary"
                text: results.problems.some(p => p.code === "authRequired") && results.sources.every(s => s.locked)
                      ? qsTr("Manage Asset Providers") : qsTr("Try again")
                onClicked: {
                    if (text === qsTr("Try again"))
                        results.refresh()
                    else
                        ShellBridge.main.openSettings("assetproviders")
                }
            }
        }
    }

    // Deleting a saved file of the user's own (an unsaved one goes without asking).
    ThemedDialog {
        id: deleteDialog

        property var item: null

        title: qsTr("Delete from Dafin")
        acceptText: qsTr("Delete")
        acceptVariant: "destructive"
        preferredWidth: Theme.dialogWidthSm
        acceptOnReturn: false

        function openFor(item) {
            deleteDialog.item = item
            open()
        }

        onAccepted: {
            if (deleteDialog.item)
                OnlineAssets.deleteUserItem(deleteDialog.item)
            deleteDialog.item = null
        }

        contentItem: Text {
            width: parent ? parent.width : 320
            wrapMode: Text.WordWrap
            text: qsTr("Delete “%1” from %2? The file you added it from is not touched, and projects that already use it keep their own copy.")
                      .arg(deleteDialog.item ? deleteDialog.item.title : "")
                      .arg(root.userCollection === "titles" ? qsTr("Titles") : root.userCollectionName)
            color: Theme.panelForeground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
        }
    }

    ToolTip {
        id: toast
        x: (root.width - width) / 2
        y: root.height - height - Theme.spacingLg
        timeout: 5000
    }
    Connections {
        target: OnlineAssets
        function onDownloadFailed(key, message) {
            toast.text = message
            toast.open()
        }
        function onNotice(message) {
            toast.text = message
            toast.open()
        }
    }
}
