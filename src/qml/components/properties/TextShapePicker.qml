import QtQuick
import Drift

// Dafin: Filmora's text shapes as a grid of thumbnails (None, Arc, Arc lower, Arch, Bulge, Flag,
// Wave, Circle...). Each thumbnail is a small grid bent by the shape itself (C++ draws the
// points, TextWarp.h), so the picture is the shape the title will take.
Flow {
    id: root

    property string shape: "none"
    signal picked(string id)

    readonly property var shapes: EditorState.textWarpShapes()
    readonly property int columns: Math.max(3, Math.floor((width + spacing) / (64 + spacing)))
    readonly property real tileWidth: (width - spacing * (columns - 1)) / columns

    spacing: 6

    Repeater {
        model: root.shapes
        delegate: Rectangle {
            id: tile
            required property var modelData
            readonly property bool current: root.shape === modelData.id
            width: root.tileWidth
            height: 58
            radius: Theme.radiusSm
            color: tile.current ? Qt.rgba(Theme.primary.r, Theme.primary.g, Theme.primary.b, 0.16)
                                : (tileHover.hovered ? Theme.panelMuted : "transparent")
            border.width: tile.current ? 2 : 1
            border.color: tile.current ? Theme.primary : Theme.panelBorder

            Canvas {
                id: thumb
                x: 8
                y: 6
                width: parent.width - 16
                height: 30
                antialiasing: true
                readonly property color ink: tile.current ? Theme.primary : Theme.foreground
                onInkChanged: requestPaint()
                onWidthChanged: requestPaint()
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.reset()
                    ctx.lineWidth = 1.2
                    ctx.strokeStyle = thumb.ink
                    // The unit square, centred and kept in proportion inside the thumbnail.
                    const side = Math.min(width, height * 2.2)
                    const sx = side
                    const sy = side
                    const ox = (width - sx) / 2
                    const oy = (height - sy) / 2
                    const lines = tile.modelData.lines || []
                    for (let l = 0; l < lines.length; ++l) {
                        const pts = lines[l]
                        ctx.beginPath()
                        for (let i = 0; i + 1 < pts.length; i += 2) {
                            const x = ox + pts[i] * sx
                            const y = oy + pts[i + 1] * sy
                            if (i === 0)
                                ctx.moveTo(x, y)
                            else
                                ctx.lineTo(x, y)
                        }
                        ctx.stroke()
                    }
                }
            }

            Text {
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 4
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: tile.modelData.label
                elide: Text.ElideRight
                color: tile.current ? Theme.primary : Theme.mutedForeground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
            }

            HoverHandler {
                id: tileHover
                cursorShape: Qt.PointingHandCursor
            }
            TapHandler {
                onTapped: root.picked(tile.modelData.id)
            }

            Accessible.role: Accessible.RadioButton
            Accessible.name: tile.modelData.label
            Accessible.checked: tile.current
        }
    }
}
