import QtQuick
import QtQuick.Shapes
import Drift

// Dafin (Pen tool): the outline of a curved Freeform mask and the handles of its points, in the clip
// frame. Dragging a knob bends the edges on that side; the opposite handle turns with it (keeping
// its own length) unless Ctrl is held, which breaks the point into a sharp turn. Each drag is one
// undo step (previewSetMaskHandles, committed on release).
Item {
    id: curves

    required property var mask      // MaskOverlay's mask delegate
    required property var frame     // the clip frame the points are normalized to
    required property var overlay   // MaskOverlay

    anchors.fill: parent

    // While a knob is dragged: the handles being written, ahead of the model.
    property var live: null
    readonly property var hs: live || mask.curveHandles
    readonly property var pts: mask.displayPoints
    readonly property real fw: Math.max(1, frame.width)
    readonly property real fh: Math.max(1, frame.height)

    function outline() {
        const n = pts.length
        if (n < 2 || hs.length !== 2 * n)
            return ""
        let d = "M " + pts[0].x * fw + " " + pts[0].y * fh
        for (let i = 0; i < n; ++i) {
            const j = (i + 1) % n
            d += " C " + (pts[i].x + hs[2 * i + 1].x) * fw + " " + (pts[i].y + hs[2 * i + 1].y) * fh
                 + " " + (pts[j].x + hs[2 * j].x) * fw + " " + (pts[j].y + hs[2 * j].y) * fh
                 + " " + pts[j].x * fw + " " + pts[j].y * fh
        }
        return d + " Z"
    }

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: Qt.rgba(0, 0, 0, 0.6)
            strokeWidth: 3
            fillColor: "transparent"
            PathSvg { path: curves.outline() }
        }
        ShapePath {
            strokeColor: Theme.c.maskOverlayVertexHandle.background
            strokeWidth: 1.5
            fillColor: "transparent"
            PathSvg { path: curves.outline() }
        }
    }

    Repeater {
        // A count, not the list: a delegate must outlive the handle values it is dragging.
        model: curves.pts.length

        delegate: Item {
            id: pointHandles
            required property int index
            anchors.fill: parent
            readonly property var p: curves.pts[index] || ({ x: 0, y: 0 })
            readonly property var hin: curves.hs[2 * index] || ({ x: 0, y: 0 })
            readonly property var hout: curves.hs[2 * index + 1] || ({ x: 0, y: 0 })
            visible: hin.x !== 0 || hin.y !== 0 || hout.x !== 0 || hout.y !== 0

            Shape {
                anchors.fill: parent
                ShapePath {
                    strokeColor: Theme.c.maskOverlayVertexHandle.background
                    strokeWidth: 1
                    fillColor: "transparent"
                    startX: (pointHandles.p.x + pointHandles.hin.x) * curves.fw
                    startY: (pointHandles.p.y + pointHandles.hin.y) * curves.fh
                    PathLine { x: pointHandles.p.x * curves.fw; y: pointHandles.p.y * curves.fh }
                    PathLine {
                        x: (pointHandles.p.x + pointHandles.hout.x) * curves.fw
                        y: (pointHandles.p.y + pointHandles.hout.y) * curves.fh
                    }
                }
            }

            Repeater {
                model: 2   // 0: the handle arriving at the point, 1: the one leaving it

                delegate: Rectangle {
                    id: knob
                    required property int index
                    readonly property var h: index === 0 ? pointHandles.hin : pointHandles.hout
                    readonly property bool hot: knobArea.containsMouse || knobArea.pressed
                    visible: h.x !== 0 || h.y !== 0
                    width: 9
                    height: 9
                    radius: 4.5
                    x: (pointHandles.p.x + h.x) * curves.fw - width / 2
                    y: (pointHandles.p.y + h.y) * curves.fh - height / 2
                    color: hot ? Theme.c.maskOverlayVertexHandle.background : Theme.c.maskOverlayVertexHandle.border
                    border.color: Theme.c.maskOverlayVertexHandle.background
                    border.width: 1.5

                    MouseArea {
                        id: knobArea
                        anchors.fill: parent
                        anchors.margins: -Theme.spacingSm
                        hoverEnabled: true
                        preventStealing: true
                        cursorShape: Qt.CrossCursor
                        onWheel: (wheel) => { wheel.accepted = false }

                        onPressed: {
                            const copy = []
                            for (const h of curves.hs)
                                copy.push({ x: h.x, y: h.y })
                            curves.live = copy
                            curves.overlay.interacting = true
                        }
                        onPositionChanged: (mouse) => {
                            if (!pressed || !curves.live)
                                return
                            const q = curves.frame.mapFromItem(knobArea, mouse.x, mouse.y)
                            const i = pointHandles.index
                            const side = knob.index
                            const dx = q.x / curves.fw - pointHandles.p.x
                            const dy = q.y / curves.fh - pointHandles.p.y
                            const next = curves.live.slice()
                            next[2 * i + side] = { x: dx, y: dy }
                            if (!(mouse.modifiers & Qt.ControlModifier)) {
                                // Smooth point: the other handle points the opposite way, its length kept.
                                const o = next[2 * i + 1 - side]
                                const otherLen = Math.hypot(o.x * curves.fw, o.y * curves.fh)
                                const len = Math.hypot(dx * curves.fw, dy * curves.fh)
                                if (len > 0 && otherLen > 0) {
                                    next[2 * i + 1 - side] = { x: -dx * otherLen / len, y: -dy * otherLen / len }
                                }
                            }
                            curves.live = next
                            EditorState.masking.previewSetMaskHandles(curves.mask.layerTrack, curves.mask.layerClip, next)
                        }
                        function finish(commit) {
                            if (!curves.live)
                                return
                            if (commit)
                                EditorState.commitPreviewDrag()
                            else
                                EditorState.cancelPreviewDrag()
                            curves.overlay.interacting = false
                            // The model first, so the knobs do not flick back to the old handles.
                            curves.overlay.refreshOverlay()
                            curves.live = null
                        }
                        onReleased: finish(true)
                        onCanceled: finish(false)
                    }
                }
            }
        }
    }
}
