import QtQuick
import QtQuick.Effects
import Drift
// Dafin: one entry in the element Animation gallery (AnimationInspector). A small stand-in for
// the clip (a rounded card) moves the way the animation moves the real clip: the pose comes from
// the engine itself (EditorState.clipAnimationPreviewSample), so the tile and the preview agree.
// It plays while `playing` (hover on a desktop, the selected tile on a phone); otherwise it shows
// the settled pose. An empty kind is the "None" tile.
Column {
    id: tile

    property string slot: "in"
    property string kind: ""
    property string label: qsTr("None")
    property bool selected: false
    property bool playing: false
    property real tileWidth: 84
    readonly property alias hovered: hover.hovered

    signal clicked()

    width: tileWidth
    spacing: 4

    // In / Out: arrive (or leave) then hold; Loop: two periods.
    readonly property real cycleMs: slot === "loop" ? 2000 : 1500
    property real progress: slot === "out" ? 0 : (slot === "loop" ? 0 : 1)
    readonly property var pose: {
        void tile.progress
        return tile.kind.length > 0
               ? EditorState.clipAnimationPreviewSample(tile.kind, tile.slot, tile.progress)
               : ({ "opacity": 1, "dx": 0, "dy": 0, "scaleX": 1, "scaleY": 1, "rotation": 0, "blur": 0, "reveal": 1 })
    }

    onPlayingChanged: {
        if (playing) {
            elapsed.restart()
        } else {
            tile.progress = tile.slot === "in" ? 1 : 0
        }
    }

    Timer {
        id: ticker
        interval: 16
        repeat: true
        running: tile.playing && tile.kind.length > 0
        onTriggered: tile.progress = (elapsed.ms() % tile.cycleMs) / tile.cycleMs
    }
    QtObject {
        id: elapsed
        property double started: 0
        function restart() { started = Date.now() }
        function ms() { return Date.now() - started }
    }

    Rectangle {
        id: frame
        width: tile.tileWidth
        height: Math.round(tile.tileWidth * 0.62)
        radius: Theme.c.clipAnimTile.radius
        color: Theme.c.clipAnimTile.background
        border.width: tile.selected ? Theme.c.clipAnimTile.borderWidthFocus : Theme.c.clipAnimTile.borderWidth
        border.color: tile.selected ? Theme.c.clipAnimTile.borderSelected
                                    : (hover.hovered ? Theme.c.clipAnimTile.borderHover : Theme.c.clipAnimTile.border)
        clip: true

        Behavior on border.color {
            ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }

        Rectangle {
            id: card
            visible: tile.kind.length > 0
            width: Math.round(frame.width * 0.42)
            height: Math.round(frame.height * 0.5)
            x: (frame.width - width) / 2 + (tile.pose.dx || 0) * frame.width
            y: (frame.height - height) / 2 + (tile.pose.dy || 0) * frame.height
            radius: 3
            color: Theme.c.clipAnimTile.element
            opacity: tile.pose.opacity === undefined ? 1 : tile.pose.opacity
            // String blur: the pose's blur is a share of the tile's height.
            layer.enabled: (tile.pose.blur || 0) > 0.001
            layer.effect: MultiEffect {
                blurEnabled: true
                blurMax: 32
                blur: Math.min(1.0, (tile.pose.blur || 0) * frame.height * 2.5 / 32)
            }
            transform: [
                Scale {
                    origin.x: card.width / 2
                    origin.y: card.height / 2
                    xScale: tile.pose.scaleX === undefined ? 1 : tile.pose.scaleX
                    yScale: tile.pose.scaleY === undefined ? 1 : tile.pose.scaleY
                },
                Rotation {
                    origin.x: card.width / 2
                    origin.y: card.height / 2
                    angle: tile.pose.rotation || 0
                }
            ]

            Text {
                anchors.centerIn: parent
                text: "Aa"
                color: Theme.c.clipAnimTile.elementForeground
                font.family: Theme.fontFamily
                font.pixelSize: Math.max(8, Math.round(parent.height * 0.5))
                font.bold: true
            }

            // Typewriter: the part of the card not typed yet is covered by the tile's own background.
            Rectangle {
                visible: (tile.pose.reveal === undefined ? 1 : tile.pose.reveal) < 0.999
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                width: Math.ceil(parent.width * (1 - (tile.pose.reveal === undefined ? 1 : tile.pose.reveal)))
                color: Theme.c.clipAnimTile.background
            }
        }

        Text {
            anchors.centerIn: parent
            visible: tile.kind.length === 0
            text: qsTr("None")
            color: Theme.c.clipAnimTile.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }

        HoverHandler {
            id: hover
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            onTapped: tile.clicked()
        }
    }

    Text {
        width: parent.width
        text: tile.label
        elide: Text.ElideRight
        horizontalAlignment: Text.AlignHCenter
        color: tile.selected ? Theme.c.clipAnimTile.foregroundSelected : Theme.c.clipAnimTile.foreground
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }
}
