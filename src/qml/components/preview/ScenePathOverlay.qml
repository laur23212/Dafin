pragma ComponentBehavior: Bound
import QtQuick
import Drift

// Dafin: the Pen tool and the on-preview handles of a Scene Title's path actors (docs/scene-titles.md,
// "Shapes and operators (v2)"). The native painter keeps drawing the shape; this item draws only the
// editing marks.
//  - Pen armed (EditorState.scenePenActive): click to put points, click the first point (three or more)
//    to close, double-click or Enter to finish an open path, Backspace takes the last point back, Esc
//    cancels. Finishing is one undo step (EditorState.sceneAddPath).
//  - A path selected (EditorState.scenePathId): drag a point to move it, drag the round handles to bend
//    the curve, double-click empty space on the path's frame to add a point at the end, Delete removes
//    the point. Every drag is one undo step, made when you let go.
//  - A path with a Repeater: a dot for the spacing between copies (drag it) and a dot on a ring for the
//    turn between copies (drag it round). Same undo rule.
// The scene canvas sits in the clip's box fitted by height and centred, as SceneTextEditor maps it.
Item {
    id: root

    property Item canvas

    readonly property int track: EditorState.selectedTrack
    readonly property int clip: EditorState.selectedClip
    readonly property bool pen: EditorState.scenePenActive
    readonly property string pathId: EditorState.scenePathId
    // Bumped by every edit so the marks follow the document.
    property int rev: 0
    // design px of the points the pen has put so far (not yet in the scene)
    property var draft: []
    property int selectedNode: -1
    // a drag in progress: node index -> {x, y, inx, iny, outx, outy}; kept off the document until release
    property var live: ({})
    property var liveOp: null

    anchors.fill: parent
    visible: root.pen || root.actor !== null
    focus: visible

    readonly property real projectW: { void EditorState.tracksRevision; return Math.max(1, EditorState.projectFile.projectWidth()) }
    readonly property real projectH: { void EditorState.tracksRevision; return Math.max(1, EditorState.projectFile.projectHeight()) }

    readonly property var doc: {
        void root.rev
        void EditorState.tracksRevision
        const r = EditorState.sceneDocument(root.track, root.clip)
        return r.ok ? r.document : null
    }
    readonly property var actor: {
        if (!doc || pathId === "")
            return null
        for (const a of doc.actors || []) {
            if (a.id === pathId && a.type === "path")
                return a
        }
        return null
    }
    readonly property var nodes: {
        if (!actor)
            return []
        if (actor.nodes)
            return actor.nodes
        return (actor.points || []).map(p => ({ "p": p }))
    }
    // The first repeater of the actor (index in operators) or -1.
    readonly property int repeaterIndex: {
        const ops = actor ? (actor.operators || []) : []
        for (let i = 0; i < ops.length; ++i) {
            if (ops[i].type === "repeater")
                return i
        }
        return -1
    }
    readonly property var repeater: repeaterIndex >= 0 ? actor.operators[repeaterIndex] : null

    function toItem(p) {
        return Qt.point(canvas.x + p.x * canvas.width / projectW, canvas.y + p.y * canvas.height / projectH)
    }
    function toCanvas(p) {
        return Qt.point((p.x - canvas.x) * projectW / Math.max(1, canvas.width),
                        (p.y - canvas.y) * projectH / Math.max(1, canvas.height))
    }
    function clipBox() {
        for (const b of EditorState.preview.clipsAtPlayhead()) {
            if (b.track === track && b.clip === clip)
                return b
        }
        return null
    }
    function fit() {
        const box = clipBox()
        const ch = doc && doc.canvas ? doc.canvas.height : 1080
        const cw = doc && doc.canvas ? doc.canvas.width : 1920
        if (!box)
            return null
        const s = box.height / ch
        return { "s": s, "ox": box.x + (box.width - cw * s) / 2, "oy": box.y }
    }
    function designToItem(x, y) {
        const f = fit()
        return f ? toItem(Qt.point(f.ox + x * f.s, f.oy + y * f.s)) : Qt.point(0, 0)
    }
    function itemToDesign(p) {
        const f = fit()
        if (!f)
            return Qt.point(0, 0)
        const c = toCanvas(p)
        return Qt.point((c.x - f.ox) / f.s, (c.y - f.oy) / f.s)
    }
    function nodeAt(i) {
        const n = root.live[i]
        if (n)
            return n
        const src = root.nodes[i] || ({ "p": [0, 0] })
        const i2 = src["in"] || [0, 0]
        const o2 = src.out || [0, 0]
        return { "x": src.p[0], "y": src.p[1], "inx": i2[0], "iny": i2[1], "outx": o2[0], "outy": o2[1] }
    }
    function commitNode(i) {
        const n = root.live[i]
        if (!n)
            return
        EditorState.sceneSetNode(root.track, root.clip, root.pathId, i, n.x, n.y, n.inx, n.iny, n.outx, n.outy)
        const copy = Object.assign({}, root.live)
        delete copy[i]
        root.live = copy
        root.rev++
    }
    // The centre the repeater turns round and spreads from: its anchor, else the middle of the points.
    function repeatCentre() {
        const a = root.repeater ? root.repeater.anchor : null
        if (Array.isArray(a) && a.length === 2)
            return Qt.point(a[0], a[1])
        let x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9
        for (let i = 0; i < root.nodes.length; ++i) {
            const n = nodeAt(i)
            x0 = Math.min(x0, n.x); x1 = Math.max(x1, n.x)
            y0 = Math.min(y0, n.y); y1 = Math.max(y1, n.y)
        }
        return Qt.point((x0 + x1) / 2, (y0 + y1) / 2)
    }
    function stepOf(name, fallback) {
        const v = root.repeater ? root.repeater[name] : undefined
        return Array.isArray(v) ? v : fallback
    }
    function finishDraft(closed) {
        if (root.draft.length >= (closed ? 3 : 2)) {
            const r = EditorState.sceneAddPath(root.track, root.clip, root.draft.map(p => [p.x, p.y]), closed, "")
            if (r.ok) {
                EditorState.scenePathId = r.id
                EditorState.scenePenActive = false
            }
        }
        root.draft = []
        root.rev++
    }

    Keys.onPressed: event => {
        if (root.pen && event.key === Qt.Key_Escape) {
            root.draft = []
            EditorState.scenePenActive = false
        } else if (root.pen && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)) {
            root.finishDraft(false)
        } else if (root.pen && event.key === Qt.Key_Backspace) {
            root.draft = root.draft.slice(0, -1)
        } else if (!root.pen && root.selectedNode >= 0 && event.key === Qt.Key_Delete) {
            EditorState.sceneRemoveNode(root.track, root.clip, root.pathId, root.selectedNode)
            root.selectedNode = -1
            root.rev++
        } else {
            return
        }
        event.accepted = true
    }

    Connections {
        target: EditorState
        function onSelectionChanged() { root.draft = []; root.selectedNode = -1; root.rev++ }
        function onTracksChanged() { root.rev++ }
    }

    // Drawing surface: the pen's clicks, and the draft and path lines.
    MouseArea {
        anchors.fill: parent
        enabled: root.pen
        cursorShape: root.pen ? Qt.CrossCursor : Qt.ArrowCursor
        onClicked: mouse => {
            const d = root.itemToDesign(Qt.point(mouse.x, mouse.y))
            if (root.draft.length >= 3) {
                const f = root.designToItem(root.draft[0].x, root.draft[0].y)
                if (Math.hypot(f.x - mouse.x, f.y - mouse.y) < 10) {
                    root.finishDraft(true)
                    return
                }
            }
            root.draft = root.draft.concat([d])
        }
        onDoubleClicked: root.finishDraft(false)
    }

    Canvas {
        id: lines
        anchors.fill: parent
        onPaint: {
            const g = getContext("2d")
            g.clearRect(0, 0, width, height)
            g.lineWidth = 1.5
            g.strokeStyle = "#7bd1c0"
            g.setLineDash([5, 4])
            if (root.draft.length > 0) {
                g.beginPath()
                root.draft.forEach((p, i) => {
                    const q = root.designToItem(p.x, p.y)
                    if (i === 0) g.moveTo(q.x, q.y); else g.lineTo(q.x, q.y)
                })
                g.stroke()
            }
            g.setLineDash([])
            g.strokeStyle = "#ffffff99"
            if (root.actor && root.selectedNode >= 0) {
                const n = root.nodeAt(root.selectedNode)
                const c = root.designToItem(n.x, n.y)
                for (const h of [[n.inx, n.iny], [n.outx, n.outy]]) {
                    if (h[0] === 0 && h[1] === 0)
                        continue
                    const e = root.designToItem(n.x + h[0], n.y + h[1])
                    g.beginPath(); g.moveTo(c.x, c.y); g.lineTo(e.x, e.y); g.stroke()
                }
            }
            if (root.repeater) {
                const m = root.repeatCentre()
                const a = root.designToItem(m.x, m.y)
                const sp = root.stepOf("positionStep", [0, 0])
                const b = root.designToItem(m.x + sp[0], m.y + sp[1])
                g.beginPath(); g.moveTo(a.x, a.y); g.lineTo(b.x, b.y); g.stroke()
                g.setLineDash([2, 4])
                g.beginPath(); g.arc(a.x, a.y, root.ringRadius(), 0, Math.PI * 2); g.stroke()
            }
        }
        Connections {
            target: root
            function onDraftChanged() { lines.requestPaint() }
            function onSelectedNodeChanged() { lines.requestPaint() }
            function onLiveChanged() { lines.requestPaint() }
            function onRevChanged() { lines.requestPaint() }
            function onActorChanged() { lines.requestPaint() }
        }
    }
    function ringRadius() {
        const p = designToItem(0, 0)
        const q = designToItem(120, 0)
        return Math.abs(q.x - p.x)
    }

    // The pen's first point: bigger, so a click on it closes the shape.
    Rectangle {
        visible: root.pen && root.draft.length > 0
        readonly property point at: root.draft.length ? root.designToItem(root.draft[0].x, root.draft[0].y) : Qt.point(0, 0)
        x: at.x - 6; y: at.y - 6; width: 12; height: 12; radius: 6
        color: "transparent"; border.color: "#7bd1c0"; border.width: 2
    }

    // Points and their curve handles.
    Repeater {
        model: root.pen ? 0 : root.nodes.length
        delegate: Item {
            id: pt
            required property int index
            readonly property var n: root.nodeAt(index)
            readonly property point at: root.designToItem(n.x, n.y)

            Rectangle {
                x: pt.at.x - 6; y: pt.at.y - 6; width: 12; height: 12
                color: root.selectedNode === pt.index ? "#7bd1c0" : "#ffffff"
                border.color: "#101418"; border.width: 1
                MouseArea {
                    anchors.fill: parent; anchors.margins: -5
                    cursorShape: Qt.SizeAllCursor
                    onPressed: root.selectedNode = pt.index
                    onPositionChanged: mouse => {
                        if (!pressed) return
                        const d = root.itemToDesign(mapToItem(root, mouse.x, mouse.y))
                        const o = root.nodeAt(pt.index)
                        const l = Object.assign({}, root.live)
                        l[pt.index] = Object.assign({}, o, { "x": d.x, "y": d.y })
                        root.live = l
                    }
                    onReleased: root.commitNode(pt.index)
                }
            }
            // in / out handles, shown for the selected point
            Repeater {
                model: root.selectedNode === pt.index ? 2 : 0
                delegate: Rectangle {
                    id: hd
                    required property int index
                    readonly property bool isOut: index === 1
                    readonly property point at: root.designToItem(pt.n.x + (isOut ? pt.n.outx : pt.n.inx),
                                                                   pt.n.y + (isOut ? pt.n.outy : pt.n.iny))
                    x: at.x - 5; y: at.y - 5; width: 10; height: 10; radius: 5
                    color: "#ecbe60"; border.color: "#101418"
                    MouseArea {
                        anchors.fill: parent; anchors.margins: -5
                        cursorShape: Qt.PointingHandCursor
                        onPositionChanged: mouse => {
                            if (!pressed) return
                            const d = root.itemToDesign(mapToItem(root, mouse.x, mouse.y))
                            const o = root.nodeAt(pt.index)
                            const l = Object.assign({}, root.live)
                            const dx = d.x - o.x, dy = d.y - o.y
                            l[pt.index] = hd.isOut ? Object.assign({}, o, { "outx": dx, "outy": dy })
                                                   : Object.assign({}, o, { "inx": dx, "iny": dy })
                            root.live = l
                        }
                        onReleased: root.commitNode(pt.index)
                    }
                }
            }
        }
    }

    // Repeater handles: spacing (drag the dot) and the turn between copies (drag round the ring).
    Rectangle {
        id: spacing
        visible: !root.pen && root.repeater !== null
        readonly property point c: root.repeatCentre()
        readonly property var sp: root.stepOf("positionStep", [0, 0])
        readonly property point at: root.designToItem(c.x + sp[0], c.y + sp[1])
        x: at.x - 6; y: at.y - 6; width: 12; height: 12; radius: 2; rotation: 45
        color: "#f07868"; border.color: "#101418"
        MouseArea {
            anchors.fill: parent; anchors.margins: -6
            cursorShape: Qt.SizeAllCursor
            onPositionChanged: mouse => {
                if (!pressed) return
                const d = root.itemToDesign(mapToItem(root, mouse.x, mouse.y))
                root.liveOp = { "positionStep": [Math.round(d.x - spacing.c.x), Math.round(d.y - spacing.c.y)] }
                lines.requestPaint()
            }
            onReleased: {
                if (root.liveOp)
                    EditorState.sceneSetOperator(root.track, root.clip, root.pathId, root.repeaterIndex, root.liveOp)
                root.liveOp = null
                root.rev++
            }
        }
    }
    Rectangle {
        id: turn
        visible: !root.pen && root.repeater !== null
        readonly property point c: root.repeatCentre()
        readonly property real deg: Number(root.repeater ? root.repeater.rotationStepDeg : 0) || 0
        readonly property point at: root.designToItem(c.x + 120 * Math.cos(deg * Math.PI / 180),
                                                      c.y + 120 * Math.sin(deg * Math.PI / 180))
        x: at.x - 6; y: at.y - 6; width: 12; height: 12; radius: 6
        color: "#7bd1c0"; border.color: "#101418"
        MouseArea {
            anchors.fill: parent; anchors.margins: -6
            cursorShape: Qt.PointingHandCursor
            onPositionChanged: mouse => {
                if (!pressed) return
                const d = root.itemToDesign(mapToItem(root, mouse.x, mouse.y))
                const a = Math.atan2(d.y - turn.c.y, d.x - turn.c.x) * 180 / Math.PI
                root.liveOp = { "rotationStepDeg": Math.round(a * 10) / 10 }
            }
            onReleased: {
                if (root.liveOp)
                    EditorState.sceneSetOperator(root.track, root.clip, root.pathId, root.repeaterIndex, root.liveOp)
                root.liveOp = null
                root.rev++
            }
        }
    }
}
