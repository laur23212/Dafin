pragma Singleton
import QtQuick
import Drift

// Dafin: the "My" area of the asset tabs and the font picker — ordered favorites and the user's
// own groups. The data lives in EditorState (AssetGroupStore, one list of ids per tab); this
// keeps what the chip bar, the cards' menus and the reorder drop areas share.
//
// Tab ids: effects, sounds, templates, transitions, shapes, stickers, titles, looks, fonts.
QtObject {
    id: groups

    readonly property string favoritesId: "__favorites__"
    // "Recently Used": filled when a card is applied or dropped (EditorState.noteAssetUsed),
    // newest first. A list like favorites, but it cannot be reordered.
    readonly property string recentId: "__recent__"

    // Bumped on every change, so a binding that reads lists through the functions below refreshes.
    property int tick: 0
    // Bumped when a Recently Used list changes. Only those lists read it: using a card (every
    // drop does) must not rebuild a Favorites or group grid, whose contents did not change.
    property int recentTick: 0

    // tabId -> the list the tab shows now (a category, favorites or a group id). Cards read it for
    // "Remove from this group" and for whether a drag may reorder.
    property var activeLists: ({})

    // The card being dragged, by item id: a drag's payload is not always the id (video stickers
    // drag as media with an empty payload), so cards name themselves. The drag's source item
    // carries groupTab / groupItem; these two are the fallback, set when the drag starts.
    property string dragTab: ""
    property string dragItem: ""

    // True when the item lists under category `id`: its main `category`, or one of the further ones in
    // `categories` (an asset may belong to several, e.g. an effect that is both Glitch and Retro).
    // Items without `categories` (older catalogs) are in their `category` only.
    function inCategory(item, id) {
        if (item.category === id)
            return true
        const all = item.categories
        return !!all && all.indexOf(id) >= 0
    }

    function isGroup(listId) {
        return typeof listId === "string" && listId.indexOf("grp-") === 0
    }

    // True when the tab has at least one favorite: tabs open on Favorites only then.
    // Dafin: online stickers starred in the Dafin / Online sections share the stickers list but
    // are not cards of the Emoji tab, so they do not count: that tab must not open on an empty
    // Favorites.
    function hasFavorites(tabId) {
        const ids = EditorState.assetListItems(tabId, favoritesId)
        if (ids.length === 0)
            return false
        const online = _onlineRead(tabId)
        for (let i = 0; i < ids.length; ++i) {
            if (!online[ids[i]])
                return true
        }
        return false
    }

    function isRecent(listId) {
        return listId === recentId
    }

    function isMyList(listId) {
        return listId === favoritesId || listId === recentId || isGroup(listId)
    }

    // Counts the card as used: it leads the tab's Recently Used list.
    function noteUsed(tabId, itemId) {
        if (tabId && itemId)
            EditorState.noteAssetUsed(tabId, String(itemId))
    }

    function setActive(tabId, listId) {
        if (!tabId || activeLists[tabId] === listId)
            return
        const next = Object.assign({}, activeLists)
        next[tabId] = listId
        activeLists = next
    }

    function activeList(tabId) {
        return activeLists[tabId] || ""
    }

    function groupsOf(tabId) {
        void tick
        return tabId ? EditorState.assetGroups(tabId) : []
    }

    function inGroup(tabId, groupId, itemId) {
        void tick
        return EditorState.isInAssetGroup(tabId, groupId, itemId)
    }

    // The items of a list in the user's order. Ids whose item is gone (an unlinked folder, a
    // removed add-on) are skipped, not removed: they come back with their item.
    function pick(tabId, listId, all, keyOf) {
        void tick
        if (listId === recentId)
            void recentTick
        const byKey = Object.create(null)
        for (let i = 0; i < all.length; ++i) {
            const key = String(keyOf(all[i]))
            if (key.length > 0 && !(key in byKey))
                byKey[key] = all[i]
        }
        const ids = EditorState.assetListItems(tabId, listId)
        const out = []
        for (let j = 0; j < ids.length; ++j) {
            if (ids[j] in byKey)
                out.push(byKey[ids[j]])
        }
        return out
    }

    // The item id of the card a drag (DropArea drag or drop event) carries for tabId, or "".
    function draggedItem(tabId, drag) {
        if (!tabId)
            return ""
        const source = drag ? drag.source : null
        if (source && source.groupTab === tabId && typeof source.groupItem === "string"
                && source.groupItem.length > 0)
            return source.groupItem
        return dragTab === tabId ? dragItem : ""
    }

    function beginDrag(tabId, itemId) {
        dragTab = tabId || ""
        dragItem = itemId || ""
    }

    function endDrag() {
        dragTab = ""
        dragItem = ""
    }

    // Asks for a name over the window that holds `anchor` and calls done(name) with it.
    function askName(anchor, title, initial, done) {
        const win = anchor ? anchor.Window.window : null
        if (!win || !win.contentItem)
            return
        const dialog = _nameDialog.createObject(win.contentItem)
        if (!dialog)
            return
        dialog.submitted.connect(done)
        dialog.openWith(title, initial || "")
    }

    // "New group…" from a card's menu or the + chip: asks for the name, makes the group and,
    // when itemId is given, puts that item in it. done(groupId) runs after.
    function newGroup(anchor, tabId, itemId, done) {
        askName(anchor, qsTr("New group"), "", function(name) {
            const id = EditorState.addAssetGroup(tabId, name, itemId || "")
            if (id.length > 0 && done)
                done(id)
        })
    }

    // ─── Favorites of online stickers (the Dafin library, GIPHY, Iconify…) ─────────────────────
    // A built-in card is found again by its id, but an online one is not in any list the app holds
    // until a search brings it back, and a GIPHY result may never come back. So the star keeps a
    // small snapshot of the item (what the card needs to draw itself) next to the id in the
    // tab's ordinary favorites list; the id is the item's key ("giphy:abc"). The Emoji tab skips
    // ids it has no card for, so the two kinds of favorite never show in each other's place.
    // Snapshots are one JSON object per tab in LayoutMemory (key -> {item, thumbnail}); a damaged
    // value reads as empty and never throws.
    property var _onlineSnapshots: ({})

    function _onlineStoreKey(tabId) {
        return "assets/" + tabId + "/onlineFavorites"
    }

    function _onlineRead(tabId) {
        if (_onlineSnapshots[tabId])
            return _onlineSnapshots[tabId]
        const map = {}
        try {
            const parsed = JSON.parse(LayoutMemory.layoutString(_onlineStoreKey(tabId), "{}"))
            if (parsed && typeof parsed === "object" && !Array.isArray(parsed)) {
                for (const key in parsed) {
                    const entry = parsed[key]
                    if (entry && typeof entry === "object" && entry.item && typeof entry.item === "object"
                            && entry.item.key === key)
                        map[key] = { "item": entry.item, "thumbnail": typeof entry.thumbnail === "string" ? entry.thumbnail : "" }
                }
            }
        } catch (e) {
            // Unreadable: start empty. The ids in the favorites list stay, so nothing else is lost.
        }
        _onlineSnapshots[tabId] = map
        return map
    }

    function _onlineWrite(tabId) {
        try {
            LayoutMemory.setLayoutString(_onlineStoreKey(tabId), JSON.stringify(_onlineRead(tabId)))
        } catch (e) {
            // Could not serialise: the favorite still works for this session.
        }
    }

    // Stars or un-stars an online card's item. `thumbnail` is the card's image source.
    function toggleOnlineFavorite(tabId, item, thumbnail) {
        if (!tabId || !item || typeof item.key !== "string" || item.key.length === 0)
            return
        const map = _onlineRead(tabId)
        if (EditorState.isAssetFavorite(tabId, item.key)) {
            EditorState.toggleAssetFavorite(tabId, item.key)
            delete map[item.key]
        } else {
            // Written before the toggle: the toggle announces the change, and the Favorites view
            // reads the snapshot when it hears it.
            map[item.key] = { "item": item, "thumbnail": thumbnail || "" }
            _onlineWrite(tabId)
            EditorState.toggleAssetFavorite(tabId, item.key)
            return
        }
        _onlineWrite(tabId)
    }

    // The starred online items of a tab, in the user's order: [{key, item, thumbnail}]. A starred
    // id with no snapshot (starred before snapshots, or a damaged value) is skipped, not removed.
    function onlineFavorites(tabId) {
        void tick
        const map = _onlineRead(tabId)
        const out = []
        for (const key of EditorState.assetListItems(tabId, favoritesId)) {
            const entry = map[key]
            if (entry)
                out.push({ "key": key, "item": entry.item, "thumbnail": entry.thumbnail })
        }
        return out
    }

    property Component _nameDialog: Component {
        NameDialog {
            acceptText: qsTr("OK")
            placeholder: qsTr("Group name")
            onClosed: destroy()
        }
    }

    property Connections _watch: Connections {
        target: EditorState
        function onAssetGroupsChanged() {
            groups.tick++
        }
        function onAssetRecentsChanged() {
            groups.recentTick++
        }
    }
}
