import QtQuick
import Drift
// Star toggle for marking an asset-browser item as a favorite.
IconButton {
    id: root

    property string tabId: ""
    property string itemId: ""
    // Dafin: an online card (the Dafin library, GIPHY…) passes its item map and picture, and the
    // star keeps a snapshot of it so the Favorites list can draw it without a search.
    property var onlineItem: null
    property string onlineThumbnail: ""

    // A binding rather than a one-shot read so a card recycled onto another item re-reads it.
    property int _favoritesTick: 0
    readonly property bool favorited: {
        void _favoritesTick
        return EditorState.isAssetFavorite(tabId, itemId)
    }

    glyph: Theme.icons.star
    variant: "ghost"
    buttonSize: 18
    iconSize: 12
    active: favorited
    tooltip: favorited ? qsTr("Remove from favorites") : qsTr("Add to favorites")

    Connections {
        target: EditorState
        function onAssetFavoritesChanged() {
            root._favoritesTick++
        }
    }

    onClicked: {
        if (root.onlineItem)
            AssetGroups.toggleOnlineFavorite(tabId, root.onlineItem, root.onlineThumbnail)
        else
            EditorState.toggleAssetFavorite(tabId, itemId)
    }
}
