import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import Drift
// One transition card. Hover (or touch) plays its preview strip.
Column {
    id: root
    required property var modelData
    required property real cardSize
    width: cardSize
    spacing: 4
    // Lift on grab — matches the media and effect cards.
    opacity: transitionDrag.active ? Theme.c.transitionPresetCard.dragOpacity : 1
    scale: transitionDrag.active ? 1.04 : 1.0

    GridView.onPooled: root.scrub = 0.45

    Behavior on opacity {
        NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }
    Behavior on scale {
        NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }

    readonly property string strip: root.modelData.previewStripPath || ""
    readonly property int frameCount: Math.max(1, root.modelData.previewFrames || 1)

    // Cards rest on a frame partway through the transition; hovering
    // plays the whole strip, which is the only way to tell many of
    // these apart (a crossfade and a dip look the same at p = 0.5).
    property real scrub: 0.45
    readonly property real framePos: Math.max(0, Math.min(frameCount - 1, scrub * (frameCount - 1)))
    readonly property int frameIndex: Math.round(framePos)

    // Dafin: hover plays the transition the way it runs between two clips in the big preview: over
    // the length a new transition gets (Settings, 0.5 s by default), with a short look at the
    // outgoing and incoming picture around it, driven by the display's own frame clock. The strip
    // has a dozen cells, so between two cells the next one is blended in by how far the playhead
    // is between them: the motion is continuous instead of stepping at 8 frames a second.
    readonly property real playSeconds: Math.max(0.3, Math.min(3, Number(EditorState.preferences
                                                 ? EditorState.preferences.transitionDurationSeconds : 0.5) || 0.5))
    readonly property real holdSeconds: 0.45
    readonly property bool playingPreview: root.frameCount > 1 && (Theme.touchUi || transitionHover.hovered)
    property real clock: 0
    readonly property int playFrom: Math.floor(framePos)
    readonly property real playBlend: playingPreview ? framePos - playFrom : 0

    // Without hover there is no way to tell a crossfade from a dip
    // to black — both rest on the same middle frame — so on touch
    // every card plays continuously instead.
    NumberAnimation on clock {
        running: root.playingPreview
        from: 0
        to: root.playSeconds + 2 * root.holdSeconds
        duration: Math.round((root.playSeconds + 2 * root.holdSeconds) * 1000)
        loops: Animation.Infinite
    }
    onClockChanged: {
        if (root.playingPreview)
            root.scrub = Math.max(0, Math.min(1, (root.clock - root.holdSeconds) / root.playSeconds))
    }

    Connections {
        target: transitionHover
        function onHoveredChanged() {
            // Playing starts on the outgoing picture, resting goes back to the middle frame.
            root.scrub = transitionHover.hovered && root.frameCount > 1 ? 0 : 0.45
        }
    }

    // Dafin: what a drop on a group chip or a reorder reads from the drag's source (AssetGroups).
    readonly property string groupTab: "transitions"
    readonly property string groupItem: root.modelData.kind || ""
    // Dafin: a drop that was accepted counts as a use (Recently Used).
    Drag.onDragFinished: (dropAction) => {
        if (dropAction !== Qt.IgnoreAction)
            AssetGroups.noteUsed("transitions", root.modelData.kind)
    }
    Drag.active: transitionDrag.active
    Drag.dragType: Drag.Automatic
    Drag.supportedActions: Qt.CopyAction
    Drag.keys: ["application/x-drift-transition"]
    Drag.mimeData: ({ "application/x-drift-transition": root.modelData.kind })
    Drag.hotSpot.x: width / 2
    Drag.hotSpot.y: cardSize / 2

    Rectangle {
        width: cardSize
        height: cardSize
        radius: Theme.c.transitionPresetCard.radius
        color: transitionHover.hovered ? Theme.c.transitionPresetCard.backgroundHover : Theme.c.transitionPresetCard.background
        border.width: transitionDrag.active ? Theme.c.transitionPresetCard.borderWidth : 0
        border.color: Theme.c.transitionPresetCard.border
        clip: true

        // The card already had a considered hover
        // scrub animation but no transition on its
        // own colours.
        Behavior on color {
            ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
        Behavior on border.width {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }

        HoverHandler {
            id: transitionHover
            cursorShape: Qt.PointingHandCursor
        }

        // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
        // panel and most never show. visible is bound after creation so the reveal delay still applies.
        Loader {
            id: tipLoader
            visible: false
            readonly property bool want: transitionHover.hovered
            property bool made: false
            onWantChanged: if (want) made = true
            active: made || want
            sourceComponent: Component {
                ThemedToolTip {
                    parent: tipLoader.parent
                    text: qsTr("%1 — drag onto where two clips meet, or on touch hold then drag").arg(root.modelData.label)
                    Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
                }
            }
        }

        TapHandler {
            acceptedButtons: Qt.RightButton
            onTapped: cardMenuLoader.popupMenu()
        }

        DragHandler {
            id: transitionDrag
            target: null
            // A finger lifts through TouchDrag instead: a platform
            // drag has no touch gesture and cannot leave the sheet.
            acceptedButtons: Qt.LeftButton
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad | PointerDevice.Stylus
            onActiveChanged: {
                if (active) {
                    AssetGroups.beginDrag("transitions", root.modelData.kind)
                    AssetDrag.begin("transition", root.modelData.kind, root.modelData.label)
                } else {
                    AssetDrag.end()
                    AssetGroups.endDrag()
                }
            }
        }

        // Hold to carry the transition onto the join between two
        // clips. This used to be a tap that applied to whatever was
        // selected, which gave no say over which boundary it landed on.
        TouchLiftArea {
            dragKind: "transition"
            payload: root.modelData.kind
            label: root.modelData.label
            glyph: Theme.icons.chevronsRight
            onLiftTapped: cardMenuLoader.popupMenu()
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

                    property bool favorited: false

                    onAboutToShow: favorited = EditorState.isAssetFavorite("transitions", root.modelData.kind)

                    ThemedMenuItem {
                        text: cardMenu.favorited ? qsTr("Remove from favorites") : qsTr("Add to favorites")
                        icon.name: Theme.icons.star
                        onTriggered: EditorState.toggleAssetFavorite("transitions", root.modelData.kind)
                    }
                    AssetGroupSubmenu {
                        tabId: "transitions"
                        itemId: root.modelData.kind
                        anchorItem: root
                    }
                    AssetGroupRemoveItem {
                        tabId: "transitions"
                        itemId: root.modelData.kind
                    }
                }
            }
        }

        AssetFavoriteButton {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 3
            tabId: "transitions"
            itemId: root.modelData.kind
        }

        SkeletonBox {
            anchors.fill: parent
            visible: root.strip.length > 0
                     && transitionStrip.status === Image.Loading
        }

        // The strip is one row of square cells; slide it rather than
        // re-decoding a sourceClipRect per frame. While playing, the
        // cell after it is laid over it at the blend between them.
        Image {
            id: transitionStrip
            visible: root.strip.length > 0
                     && status === Image.Ready
            source: root.strip.length > 0
                    ? EditorState.imageUrl(root.strip) : ""
            height: parent.height
            width: parent.height * root.frameCount
            x: -(root.playingPreview ? root.playFrom : root.frameIndex) * parent.height
            // Height only: the width follows the strip's aspect, so each
            // frame stays a whole cell.
            sourceSize.height: Math.ceil(parent.height * Screen.devicePixelRatio)
            fillMode: Image.Stretch
            asynchronous: true
            smooth: true
        }
        Image {
            visible: transitionStrip.visible && root.playBlend > 0.001
            source: transitionStrip.source
            height: parent.height
            width: transitionStrip.width
            x: -Math.min(root.frameCount - 1, root.playFrom + 1) * parent.height
            opacity: root.playBlend
            sourceSize: transitionStrip.sourceSize
            fillMode: Image.Stretch
            asynchronous: true
            smooth: true
        }

        IconGlyph {
            anchors.centerIn: parent
            visible: root.strip.length === 0
                     || transitionStrip.status === Image.Error
            glyph: Theme.icons.chevronsRight
            iconSize: Theme.iconSizeXl
            iconColor: Theme.c.transitionPresetCard.icon
        }
    }

    Text {
        width: parent.width
        text: root.modelData.label
        color: Theme.c.transitionPresetCard.foreground
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeCard
        font.weight: Font.Medium
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        maximumLineCount: 2
        elide: Text.ElideRight
    }
}
