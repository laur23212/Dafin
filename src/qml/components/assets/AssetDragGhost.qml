import QtQuick
import Drift

// Dafin: the card that hangs off the pointer during a native (QDrag) asset drag, as in Filmora: a
// small thumbnail card with a green plus. Native drags show no picture unless Drag.imageSource
// is set, and the source must exist before the drag starts, so it is drawn once into an image
// (grabToImage) when the card is pressed. Use:
//   AssetDragGhost { id: ghost; thumbnail: ...; label: ...; glyph: ... }
//   Drag.imageSource: ghost.imageUrl
//   Drag.hotSpot.x: ghost.ready ? ghost.hotX : <old>      (the pointer at the card's corner)
//   on press: ghost.prepare()
// Until the image is ready (or if it fails) the drag looks as it did before.
//
// As in Filmora, the pointer's tip sits on the card's bottom-left corner, the card hangs up and to
// the right of it and the plus just under the tip. The point that decides where the clip lands
// (the pointer) is therefore never hidden under the card, and the landing outline on the timeline
// starts exactly at the tip. With the pointer mid-card the outline started under the card, 40 px
// from the plus that looked like the drop point.
Item {
    id: g

    // Image file URL already resolved with EditorState.imageUrl, or "".
    property url thumbnail: ""
    property string label: ""
    property string glyph: ""

    // The card itself, and the picture around it: room on the left for the pointer's tip and
    // below for the plus.
    readonly property real cardWidth: 96
    readonly property real cardHeight: 60
    readonly property real cardLeft: 3
    readonly property real cardTop: 2
    readonly property real plusSize: 18
    readonly property real ghostWidth: cardLeft + cardWidth + 2
    readonly property real ghostHeight: cardTop + cardHeight + 9 + plusSize + 2
    // Pointer position inside the picture: the card's bottom-left corner (Wayland compositors
    // deliver the drop point relative to it, so it must be the point the timeline places at).
    readonly property real hotX: cardLeft
    readonly property real hotY: cardTop + cardHeight
    property bool ready: false
    property url imageUrl: ""

    width: 0
    height: 0

    // A recycled grid card or a changed thumbnail must not keep dragging the old picture.
    function reset() {
        ready = false
        imageUrl = ""
    }
    onThumbnailChanged: reset()
    onLabelChanged: reset()

    function prepare() {
        if (ready || loader.active)
            return
        loader.active = true
        Qt.callLater(function () {
            if (!loader.item)
                return
            loader.item.grabToImage(function (result) {
                if (result && result.url.toString().length > 0) {
                    g.imageUrl = result.url
                    g.ready = true
                }
                loader.active = false
            })
        })
    }

    Loader {
        id: loader
        active: false
        // Far outside the card so it is never seen; grabToImage still renders it.
        x: -4000
        y: -4000
        sourceComponent: Item {
            width: g.ghostWidth
            height: g.ghostHeight
            Rectangle {
                x: g.cardLeft
                y: g.cardTop
                width: g.cardWidth
                height: g.cardHeight
                radius: Theme.c.touchDragGhost.radius
                color: Theme.c.touchDragGhost.background
                border.width: Theme.c.touchDragGhost.borderWidth
                border.color: Theme.c.touchDragGhost.border
                clip: true
                opacity: 0.92
                Image {
                    id: thumb
                    anchors.fill: parent
                    visible: g.thumbnail.toString().length > 0 && status === Image.Ready
                    source: g.thumbnail
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: false
                    // Dafin: decoded at the ghost's size (twice, for high-DPI screens). Read on
                    // the GUI thread at the press, so a large thumbnail decoded whole held up
                    // the start of every drag.
                    sourceSize: Qt.size(g.ghostWidth * 2, g.ghostHeight * 2)
                }
                IconGlyph {
                    anchors.centerIn: parent
                    visible: !thumb.visible && g.glyph.length > 0
                    glyph: g.glyph
                    iconSize: Theme.iconSizeXl
                    iconColor: Theme.c.touchDragGhost.icon
                }
                Text {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: 3
                    text: g.label
                    visible: text.length > 0
                    color: Theme.c.touchDragGhost.foreground
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                    font.weight: Font.Medium
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                }
            }
            // The green "will be added" plus, just under the pointer's tip as in Filmora.
            Rectangle {
                width: g.plusSize
                height: g.plusSize
                radius: g.plusSize / 2
                x: g.hotX - 3
                y: g.hotY + 9
                color: "#2fd6a5"
                border.width: 2
                border.color: "#1b1f24"
                Text {
                    anchors.centerIn: parent
                    text: "+"
                    color: "#10231d"
                    font.pixelSize: 14
                    font.bold: true
                }
            }
        }
    }
}
