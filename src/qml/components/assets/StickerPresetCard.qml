import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import Drift
// One sticker in the stickers browser.
Column {
    id: root

    required property var modelData
    required property real cardSize
    signal added()
    width: cardSize
    spacing: Theme.spacingSm
    opacity: stickerDrag.active ? Theme.c.stickerPresetCard.dragOpacity : 1
    scale: stickerDrag.active ? 1.04 : (stickerDrag.pressed ? 0.97 : 1.0)

    Behavior on opacity {
        NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }
    Behavior on scale {
        NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }

    Rectangle {
        id: face
        width: cardSize
        height: cardSize
        radius: Theme.c.stickerPresetCard.radius
        color: stickerDrag.hovered ? Theme.c.stickerPresetCard.backgroundHover : Theme.c.stickerPresetCard.background
        clip: true

        Behavior on color {
            ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }

        SkeletonBox {
            anchors.fill: parent
            anchors.margins: Theme.pagePadding
            visible: stickerImage.status === Image.Loading
        }

        // Dafin: what the card shows. A video sticker (a linked Filmora element) shows its
        // thumbnail; one without a thumbnail has no picture (builtinStickers sends none), and asks
        // the image reader for nothing.
        readonly property string picture: modelData.thumbnail !== undefined ? (modelData.thumbnail || "")
                                                                            : (modelData.path || "")

        Image {
            id: stickerImage
            anchors.fill: parent
            anchors.margins: Theme.pagePadding
            // "?thumb=1": a big picture is decoded once and kept as a card-sized PNG
            // (DriftImageProvider), so a grid of hundreds of linked stickers stops decoding every
            // one of them whole on each visit.
            source: face.picture.length > 0 ? EditorState.imageUrl(face.picture) + "?thumb=1" : ""
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            sourceSize: Qt.size(Math.ceil((cardSize - Theme.pagePadding * 2) * Screen.devicePixelRatio),
                                 Math.ceil((cardSize - Theme.pagePadding * 2) * Screen.devicePixelRatio))
            opacity: status === Image.Ready ? 1 : 0

            Behavior on opacity {
                NumberAnimation { duration: Theme.durationBase; easing.type: Theme.easing }
            }
        }

        IconGlyph {
            anchors.centerIn: parent
            visible: stickerImage.status === Image.Error && !modelData.video
            glyph: Theme.icons.error
            iconSize: Theme.iconSizeLg
            iconColor: Theme.c.stickerPresetCard.icon
        }

        // Dafin: a video sticker with no picture (or one that failed) shows the film icon large.
        IconGlyph {
            anchors.centerIn: parent
            visible: !!modelData.video && stickerImage.status !== Image.Ready && stickerImage.status !== Image.Loading
            glyph: Theme.icons.film
            iconSize: Theme.iconSizeLg
            iconColor: Theme.c.stickerPresetCard.icon
        }

        // Dafin: a video sticker plays from its file, so it is marked as one.
        IconGlyph {
            visible: !!modelData.video
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: 4
            glyph: Theme.icons.film
            iconSize: Theme.iconSizeSm
            iconColor: Theme.c.stickerPresetCard.icon
        }

        // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
        // panel and most never show. visible is bound after creation so the reveal delay still applies.
        Loader {
            id: tipLoader
            visible: false
            readonly property bool want: stickerDrag.hovered && !stickerDrag.active
            property bool made: false
            onWantChanged: if (want) made = true
            active: made || want
            sourceComponent: Component {
                ThemedToolTip {
                    parent: tipLoader.parent
                    text: qsTr("%1 — click to add, or drag to the timeline or preview").arg(modelData.label)
                    Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
                }
            }
        }

        AssetDragSource {
            id: stickerDrag
            hasContextMenu: true
            onContextMenuRequested: {
                cardMenuLoader.active = true
                if (cardMenuLoader.item)
                    cardMenuLoader.item.popup()
            }
            anchors.fill: parent
            // Dafin: a video sticker drags as its file, like a file from the file manager: it is
            // imported into Media on the way and lands as a video clip (transparency kept).
            kind: modelData.video ? "media" : "sticker"
            payload: modelData.video ? "" : modelData.id
            fileUrl: modelData.video ? EditorState.fileUrl(modelData.path) : ""
            groupTab: "stickers"
            groupItem: modelData.id
            label: modelData.label
            thumbnail: face.picture
            onTapped: {
                if (modelData.video) {
                    MediaImport.importUrls([EditorState.fileUrl(modelData.path)], true, function (count) {
                        // The rows it reports are the last `count` in the library.
                        if (count > 0)
                            EditorState.addClipFromAsset(AssetLibrary.count - count)
                    })
                } else {
                    EditorState.addStickerClip(modelData.id, -1)
                }
                added()
            }
        }

        AssetQuickAddButton {
            z: 5
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 4
            revealed: stickerDrag.hovered
            tooltip: qsTr("Add at playhead")
            onClicked: stickerDrag.tapped()
        }

        // Dafin: made on the first right-click, not with the card. A menu with its items and the
        // group submenu is a few dozen objects; every card in the grid built one up front, and
        // again for each card a scroll brings in.
        Loader {
            id: cardMenuLoader
            active: false
            sourceComponent: Component {
                ThemedContextMenu {
                    id: cardMenu

                    property bool favorited: false

                    onAboutToShow: favorited = EditorState.isAssetFavorite("stickers", modelData.id)

                    ThemedMenuItem {
                        text: qsTr("Add at playhead")
                        icon.name: Theme.icons.plus
                        onTriggered: stickerDrag.tapped()
                    }
                    ThemedMenuItem {
                        text: cardMenu.favorited ? qsTr("Remove from favorites") : qsTr("Add to favorites")
                        icon.name: Theme.icons.star
                        onTriggered: EditorState.toggleAssetFavorite("stickers", modelData.id)
                    }
                    AssetGroupSubmenu {
                        tabId: "stickers"
                        itemId: modelData.id
                        anchorItem: root
                    }
                    AssetGroupRemoveItem {
                        tabId: "stickers"
                        itemId: modelData.id
                    }
                }
            }
        }

        AssetFavoriteButton {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 3
            tabId: "stickers"
            itemId: modelData.id
        }
    }

    Text {
        width: parent.width
        text: modelData.label
        color: Theme.c.stickerPresetCard.foregroundMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeCard
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
    }
}
