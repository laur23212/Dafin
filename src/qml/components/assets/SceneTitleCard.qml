import QtQuick
import QtQuick.Controls.Basic
import Drift
// Dafin: one Scene Title card (Titles › Scenes). The picture is the native scene renderer's own
// frame (image://scenetitle); on hover it plays the scene from its first entrance to its exit, at
// its real speed and the project's frame rate (CardFramePlayer).
Column {
    id: root
    required property var modelData
    required property real cardSize
    signal added()
    signal deleteRequested(var scene)
    width: cardSize
    spacing: Theme.spacingSm

    readonly property real duration: Number(root.modelData.duration || 6)

    opacity: sceneDrag.active ? Theme.c.textStylePackCard.dragOpacity : 1
    scale: sceneDrag.active ? 1.04 : sceneDrag.pressed ? 0.97 : (sceneDrag.hovered ? 1.02 : 1.0)
    Behavior on scale {
        NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }

    Rectangle {
        width: parent.width
        height: Math.round(width * 0.5625)
        radius: Theme.radiusSm
        color: "#090c11"
        clip: true

        // The still (middle of the hold). While hovered, the player draws the scene's frames ahead
        // in the background and plays them on the display's own clock; the still stays until the
        // first frames are in, so the card never blinks to empty while heavier titles render.
        Image {
            id: still
            anchors.fill: parent
            asynchronous: true
            cache: true
            fillMode: Image.PreserveAspectFit
            sourceSize: Qt.size(384, 216)
            source: "image://scenetitle/" + root.modelData.id
            visible: !player.ready
        }
        CardFramePlayer {
            id: player
            anchors.fill: parent
            source: "scenetitle"
            key: root.modelData.id
            duration: root.duration
            fps: EditorState.projectFile ? EditorState.projectFile.projectFps() : 30
            playing: sceneDrag.hovered && !sceneDrag.active
        }

        AssetDragSource {
            id: sceneDrag
            hasContextMenu: true
            onContextMenuRequested: cardMenuLoader.popupMenu()
            anchors.fill: parent
            kind: "sceneTitle"
            payload: root.modelData.id
            groupTab: "titles"
            groupItem: root.modelData.id
            label: root.modelData.label
            glyph: Theme.icons.type
            onTapped: {
                EditorState.addSceneTitleClip(root.modelData.id, -1, -1)
                root.added()
            }
        }

        // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
        // panel and most never show. visible is bound after creation so the reveal delay still applies.
        Loader {
            id: tipLoader
            visible: false
            readonly property bool want: sceneDrag.hovered && !sceneDrag.active
            property bool made: false
            onWantChanged: if (want) made = true
            active: made || want
            sourceComponent: Component {
                ThemedToolTip {
                    parent: tipLoader.parent
                    text: qsTr("%1 — click to add at the playhead, or drag it onto the timeline. It lands as one clip.").arg(root.modelData.label)
                    Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
                }
            }
        }

        AssetQuickAddButton {
            z: 5
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 4
            revealed: sceneDrag.hovered
            tooltip: qsTr("Add at playhead")
            onClicked: sceneDrag.tapped()
        }

        // Dafin: built on first use. Each card of a grid built its menu up front, a few dozen
        // objects, again for every card a scroll or a tab switch brought in.
        Loader {
            id: cardMenuLoader
            active: false
            readonly property bool menuVisible: item ? item.visible : false
            function popupMenu() {
                active = true
                if (item)
                    item.popup()
            }
            sourceComponent: Component {
                ThemedContextMenu {
                    id: cardMenu
                    ThemedMenuItem {
                        text: qsTr("Add at playhead")
                        icon.name: Theme.icons.plus
                        onTriggered: sceneDrag.tapped()
                    }
                    ThemedMenuItem {
                        visible: root.modelData.origin === "installed"
                        height: visible ? implicitHeight : 0
                        text: qsTr("Remove")
                        icon.name: Theme.icons.trash
                        onTriggered: root.deleteRequested(root.modelData)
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

        // Dafin: Scene Titles can be favorites too, like every other title card (it was missing here,
        // so the star only showed on text styles and saved templates).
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
        color: sceneDrag.hovered ? Theme.c.textStylePackCard.foregroundHover : Theme.c.textStylePackCard.foregroundMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }
}
