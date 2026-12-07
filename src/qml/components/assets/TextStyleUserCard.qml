import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import Drift
// One user-saved text style card.
Column {
    id: root
    required property var modelData
    required property real cardSize
    signal added()
    signal exportRequested(var preset)
    signal renameRequested(var preset)
    signal deleteRequested(var preset)
    signal detailsRequested(var preset)
    signal duplicateRequested(var preset)
    // Dafin: a template installed from a file: it can be removed, not edited.
    property bool installed: false
    width: cardSize
    spacing: Theme.spacingSm

    opacity: userDrag.active ? Theme.c.textStyleUserCard.dragOpacity : 1
    scale: userDrag.active ? 1.04 : userDrag.pressed ? 0.97 : (userDrag.hovered ? 1.02 : 1.0)
    Behavior on scale {
        NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }

    TextStylePackThumb {
        width: parent.width
        height: Math.round(width * 0.55)
        presetId: root.modelData.id
        hovered: userDrag.hovered
        // Dafin: "Update template" changes the look under the same id; the playing card's frames
        // follow it.
        revision: {
            const text = JSON.stringify(root.modelData.style || {})
            let h = 0
            for (let i = 0; i < text.length; ++i)
                h = (h * 31 + text.charCodeAt(i)) | 0
            return h
        }

        AssetDragSource {
            id: userDrag
            anchors.fill: parent
            kind: "textStyle"
            payload: root.modelData.id
            groupTab: "titles"
            groupItem: root.modelData.id
            label: root.modelData.label
            glyph: Theme.icons.type
            hasContextMenu: true
            onContextMenuRequested: cardMenuLoader.popupMenu()
            onTapped: {
                EditorState.addTextClip("", -1, root.modelData.id)
                added()
            }
        }

        // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
        // panel and most never show. visible is bound after creation so the reveal delay still applies.
        Loader {
            id: tipLoader
            visible: false
            readonly property bool want: userDrag.hovered && !userDrag.active
            property bool made: false
            onWantChanged: if (want) made = true
            active: made || want
            sourceComponent: Component {
                ThemedToolTip {
                    parent: tipLoader.parent
                    text: qsTr("%1 — click to add at the playhead, or drag it onto the timeline or the preview. It lands with its own words: click it on the preview to change them.").arg(root.modelData.label)
                    Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
                }
            }
        }

        IconButton {
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: 2
            visible: userDrag.hovered || (cardMenuLoader.item ? cardMenuLoader.item.visible : false)
            glyph: Theme.icons.ellipsis
            variant: "ghost"
            buttonSize: 20
            iconSize: 12
            tooltip: qsTr("Template options")
            onClicked: cardMenuLoader.popupMenu()
        }

        AssetQuickAddButton {
            z: 5
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 4
            revealed: userDrag.hovered
            tooltip: qsTr("Add at playhead")
            onClicked: userDrag.tapped()
        }

        // Dafin: made on the first right-click, not with the card. The menu, its items and the group
        // submenu are a few dozen objects; every card of a grid built one, and so did each card a
        // scroll or a tab switch brought in.
        Loader {
            id: cardMenuLoader
            active: false
            function popupMenu() {
                active = true
                if (item)
                    item.popup()
            }
            sourceComponent: Component {
                ThemedContextMenu {
                    id: cardMenu

                    ThemedMenuItem {
                        visible: !root.installed
                        height: visible ? implicitHeight : 0
                        text: qsTr("Details and category…")
                        icon.name: Theme.icons.pencil
                        onTriggered: detailsRequested(root.modelData)
                    }
                    ThemedMenuItem {
                        visible: !root.installed
                        height: visible ? implicitHeight : 0
                        text: qsTr("Rename…")
                        icon.name: Theme.icons.pencil
                        onTriggered: renameRequested(root.modelData)
                    }
                    ThemedMenuItem {
                        visible: !root.installed
                        height: visible ? implicitHeight : 0
                        text: qsTr("Duplicate")
                        icon.name: Theme.icons.copy
                        onTriggered: duplicateRequested(root.modelData)
                    }
                    ThemedMenuItem {
                        visible: !root.installed
                        height: visible ? implicitHeight : 0
                        text: qsTr("Export…")
                        icon.name: Theme.icons.folderOutput
                        onTriggered: exportRequested(root.modelData)
                    }
                    ThemedMenuSeparator {
                        visible: !root.installed
                        height: visible ? implicitHeight : 0
                    }
                    ThemedMenuItem {
                        text: root.installed ? qsTr("Remove") : qsTr("Delete")
                        icon.name: Theme.icons.trash
                        onTriggered: deleteRequested(root.modelData)
                    }
                    ThemedMenuSeparator { }
                    ThemedMenuItem {
                        text: AssetGroups.tick >= 0 && EditorState.isAssetFavorite("titles", root.modelData.id)
                              ? qsTr("Remove from favorites") : qsTr("Add to favorites")
                        icon.name: Theme.icons.star
                        onTriggered: EditorState.toggleAssetFavorite("titles", root.modelData.id)
                    }
                    AssetGroupSubmenu {
                        tabId: "titles"
                        itemId: root.modelData.id
                        anchorItem: root
                    }
                    AssetGroupRemoveItem {
                        tabId: "titles"
                        itemId: root.modelData.id
                    }
                }
            }
        }

        // Dafin: titles can be favorites too.
        AssetFavoriteButton {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: 3
            tabId: "titles"
            itemId: root.modelData.id
        }
    }

    Text {
        width: parent.width
        text: root.modelData.label
        elide: Text.ElideRight
        horizontalAlignment: Text.AlignHCenter
        color: userDrag.hovered ? Theme.c.textStyleUserCard.foregroundHover : Theme.c.textStyleUserCard.foregroundMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs

        Behavior on color {
            ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }
}
