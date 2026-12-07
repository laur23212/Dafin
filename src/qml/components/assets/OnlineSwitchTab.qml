import QtQuick
import Drift

// Wraps a built-in asset tab (Stickers, Audio effects, Text styles) with an "Online | Built-in"
// switch at the top. Online shows OnlineAssetBrowser for `onlineKinds`; the choice is remembered
// per tab. `builtin` is the tab's original component, untouched.
//
// Dafin: Stickers also passes `originals` (Dafin's own bundled stickers) and opens on it:
// Dafin | Emoji | Online. Nothing online is asked for until the Online section is opened.
//
// Dafin: files dragged onto the tab from the computer join the user's own library for it —
// Lottie files go to My Lotties (Stickers), audio to My sounds (Audio), .mogrt templates (or a
// .zip with one and its preview) to Titles — and the view jumps to them. The assets panel's own
// DropArea routes the drop (AssetsPanel.routeDroppedUrls) and calls setOnline/showUserFiles here;
// other files are imported into Media as before.
Item {
    id: root

    required property string tabId
    property var onlineKinds: []
    property string builtinLabel: qsTr("Built-in")
    property Component builtin
    // Dafin: an optional first section, the stickers that come with Dafin, shown before everything else.
    property Component originals
    property string originalsLabel: qsTr("Dafin")
    property bool allowLinks: true
    // Dafin: Titles lists its built-in Text styles first and opens on them.
    property bool builtinFirst: false

    readonly property string userCollection: OnlineAssets.userCollectionForKinds(root.onlineKinds)

    function showUserFiles() {
        if (!root.online)
            root.setOnline(true)
        if (content.item && content.item.showUserFiles)
            content.item.showUserFiles()
    }

    // AssetsPanel remembers search/category per tab through these (forwarded to the active side).
    property string searchText: ""
    property string activeCategory: ""
    readonly property var categories: content.item && content.item.categories ? content.item.categories : []

    signal added()
    signal builtinLoaded(var item)
    // Dafin: the built-in side while it is shown (Titles' TextAssetsTab, say), else null.
    readonly property Item builtinItem: root.mode === "builtin" ? content.item : null

    // "originals" | "builtin" | "online". With an originals section the choice is kept under its own key,
    // so a tab that used to open on Online now opens on the Dafin stickers once.
    readonly property bool hasOriginals: !!root.originals
    readonly property string modeKey: "assets/" + tabId + (hasOriginals ? "/section" : "/mode")
    property string mode: {
        const fallback = root.hasOriginals ? "originals" : (builtinFirst ? "builtin" : "online")
        const saved = LayoutMemory.layoutString(root.modeKey, fallback)
        return (saved === "originals" && !root.hasOriginals) ? fallback : saved
    }
    readonly property bool online: root.mode === "online"
    // `on` false goes to the built-in side (Emoji, Text styles…), not the originals.
    // Dafin: with a key ("text" for Titles), a 1 2 3 4 "per row" control sits at the right of the
    // header and the choice is kept (LayoutMemory assets/<key>/columns). Both sides get it: the
    // built-in tab as `columns`, the online browser as `titleColumns`.
    property string densityKey: ""
    property int columns: densityKey.length > 0
                          ? Math.max(1, Math.min(4, Math.round(LayoutMemory.layoutNumber("assets/" + densityKey + "/columns", 2))))
                          : 2
    function setColumns(n) {
        root.columns = n
        LayoutMemory.setLayoutNumber("assets/" + root.densityKey + "/columns", n)
    }
    function pushColumns() {
        const it = content.item
        if (!it || root.densityKey.length === 0)
            return
        if (it.columns !== undefined)
            it.columns = root.columns
        if (it.titleColumns !== undefined)
            it.titleColumns = root.columns
    }
    onColumnsChanged: pushColumns()

    function setOnline(on) {
        root.setMode(on ? "online" : "builtin")
    }
    function setMode(next) {
        root.mode = next
        LayoutMemory.setLayoutString(root.modeKey, next)
    }

    Row {
        id: switcher
        x: Theme.spacingSm
        y: Theme.spacingXs
        height: 30
        spacing: 2

        Repeater {
            model: root.hasOriginals
                   ? [{ mode: "originals", label: root.originalsLabel }, { mode: "builtin", label: root.builtinLabel },
                      { mode: "online", label: qsTr("Online") }]
                   : root.builtinFirst
                     ? [{ mode: "builtin", label: root.builtinLabel }, { mode: "online", label: qsTr("Online") }]
                     : [{ mode: "online", label: qsTr("Online") }, { mode: "builtin", label: root.builtinLabel }]
            delegate: Rectangle {
                required property var modelData
                readonly property bool selected: root.mode === modelData.mode
                width: segLabel.implicitWidth + Theme.spacingLg * 2
                height: switcher.height
                radius: Theme.radiusSm
                color: selected ? Theme.panelAccent : (segHover.hovered ? Theme.c.assetsPanel.optionBackgroundHover : "transparent")
                border.width: selected ? 1 : 0
                border.color: Theme.panelBorder
                Text {
                    id: segLabel
                    anchors.centerIn: parent
                    text: parent.modelData.label
                    color: parent.selected ? Theme.primary : Theme.panelForeground
                    font.pixelSize: Theme.fontSizeSm
                    font.weight: parent.selected ? Font.DemiBold : Font.Normal
                }
                HoverHandler { id: segHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: root.setMode(parent.modelData.mode) }
                Accessible.role: Accessible.RadioButton
                Accessible.name: modelData.label
                Accessible.checked: selected
            }
        }
    }

    // Dafin: how many cards per row (Titles). Small and quiet; the hover tip says what it is.
    Row {
        id: density
        visible: root.densityKey.length > 0
        anchors.right: parent.right
        anchors.rightMargin: Theme.spacingSm
        anchors.verticalCenter: switcher.verticalCenter
        height: 24
        spacing: 1

        Repeater {
            model: [1, 2, 3, 4]
            delegate: Rectangle {
                required property int modelData
                readonly property bool selected: root.columns === modelData
                width: 22
                height: density.height
                radius: Theme.radiusSm
                color: selected ? Theme.panelAccent : (densityHover.hovered ? Theme.c.assetsPanel.optionBackgroundHover : "transparent")
                border.width: selected ? 1 : 0
                border.color: Theme.panelBorder
                Text {
                    anchors.centerIn: parent
                    text: parent.modelData
                    color: parent.selected ? Theme.primary : Theme.mutedForeground
                    font.pixelSize: Theme.fontSizeXs
                    font.weight: parent.selected ? Font.DemiBold : Font.Normal
                }
                HoverHandler { id: densityHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: root.setColumns(parent.modelData) }
                // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
                // panel and most never show. visible is bound after creation so the reveal delay still applies.
                Loader {
                    id: tipLoader
                    visible: false
                    readonly property bool want: densityHover.hovered
                    property bool made: false
                    onWantChanged: if (want) made = true
                    active: made || want
                    sourceComponent: Component {
                        ThemedToolTip {
                            parent: tipLoader.parent
                            text: qsTr("%n per row", "", parent.modelData)
                            Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
                        }
                    }
                }
                Accessible.role: Accessible.RadioButton
                Accessible.name: qsTr("%n per row", "", modelData)
                Accessible.checked: selected
            }
        }
    }

    Loader {
        id: content
        anchors.top: switcher.bottom
        anchors.topMargin: Theme.spacingXs
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: dropHint.visible ? dropHint.top : parent.bottom
        anchors.bottomMargin: dropHint.visible ? Theme.spacingXs : 0
        sourceComponent: root.mode === "online" ? onlineComponent
                       : root.mode === "originals" ? root.originals : root.builtin
        onLoaded: {
            root.pushColumns()
            if (root.mode === "builtin")
                root.builtinLoaded(item)
        }
    }

    // A quiet reminder, in both modes, that the tab takes the user's own files.
    Text {
        id: dropHint
        visible: root.userCollection.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: Theme.spacingSm
        anchors.rightMargin: Theme.spacingSm
        anchors.bottomMargin: Theme.spacingXs
        wrapMode: Text.WordWrap
        maximumLineCount: 2
        elide: Text.ElideRight
        color: Theme.mutedForeground
        opacity: 0.85
        font.pixelSize: Theme.fontSizeXs
        text: root.userCollection === "titles"
              ? qsTr("You can add new title effects by dragging .mogrt files (or a .zip with a .mogrt and its preview) into this tab and pressing Save.")
              : root.userCollection === "sounds"
                ? qsTr("You can add new sounds by dragging audio files into this tab and pressing Save. They stay in My sounds.")
                : qsTr("You can add new Lotties by dragging .json or .lottie files into this tab and pressing Save. They stay in My Lotties.")
    }

    Component {
        id: onlineComponent
        OnlineAssetBrowser {
            kinds: root.onlineKinds
            allowLinks: root.allowLinks
            onAdded: root.added()
        }
    }
}
