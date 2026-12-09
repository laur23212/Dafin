import QtQuick
import QtQuick.Shapes
import Drift

// Dafin: the layers of a Scene Title — the camera, the actors and the nulls — with parenting.
// A child is indented under its parent and shows a link icon. "Parent" is a dropdown, and the little
// link handle at the end of a row is a pickwhip: drag it onto another layer to make that layer the
// parent. A loop, the camera, or a layer inside a group is refused with the reason, in words.
// Deleting a parent that has children keeps it as an empty null, so the children stay where they are;
// "Unparent and bake" is a separate action that writes the children's keys and cuts the link.
Column {
    id: root

    required property SceneContext ctx
    spacing: Theme.spacingSm

    readonly property var rows: {
        void ctx.rev
        void ctx.t
        return ctx.ask("layerRows", { t: ctx.t }) || []
    }
    readonly property real rowH: 30
    property string selected: ""
    // The layer the pickwhip is dragged from, and where the pointer is, in this column's coordinates.
    property string whipFrom: ""
    property point whipTo: Qt.point(0, 0)
    property int whipOver: -1

    function hasChildren(id) { return rows.some(r => r.parent === id) }
    function indexAt(y) { return Math.max(-1, Math.min(rows.length - 1, Math.floor((y - header.height - root.spacing) / rowH))) }

    Row {
        id: header
        spacing: Theme.spacingSm
        ThemedButton {
            glyph: Theme.icons.plus
            text: qsTr("Add Null")
            tooltip: qsTr("An empty layer that draws nothing. Link several layers to it, then move or scale the null to move them all together.")
            onClicked: ctx.run("add_null", ({}))
        }
        IconButton {
            glyph: Theme.icons.undo
            tooltip: qsTr("Undo")
            onClicked: EditorState.undo()
        }
        IconButton {
            glyph: Theme.icons.redo
            tooltip: qsTr("Redo")
            onClicked: EditorState.redo()
        }
    }

    ThemedLabel {
        width: parent.width
        wrapMode: Text.WordWrap
        visible: root.rows.length === 0
        text: qsTr("No layers yet. Add a null to group things, or add a camera in the Camera section.")
    }

    Column {
        id: list
        width: parent.width
        Repeater {
            model: root.rows
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                readonly property bool sel: root.selected === modelData.id
                width: list.width
                height: root.rowH
                radius: Theme.radiusSm
                color: root.whipOver === index && root.whipFrom !== "" ? Theme.popoverHover : (sel ? Theme.panelSecondaryBg : "transparent")
                border.width: root.whipOver === index && root.whipFrom !== "" ? 1 : 0
                border.color: Theme.accent
                opacity: modelData.hidden ? 0.5 : 1
                activeFocusOnTab: true
                Keys.onDeletePressed: ctx.run("delete_scene_actor", { actor: modelData.id })
                Keys.onReturnPressed: root.selected = modelData.id

                MouseArea { anchors.fill: parent; onClicked: { root.selected = row.modelData.id; row.forceActiveFocus() } }

                Row {
                    anchors.fill: parent
                    anchors.leftMargin: 4 + modelData.indent * 14
                    spacing: 4
                    IconGlyph {
                        anchors.verticalCenter: parent.verticalCenter
                        glyph: modelData.kind === "camera" ? Theme.icons.video : modelData.kind === "null" ? Theme.icons.crosshair : Theme.icons.layers
                        iconSize: 14
                    }
                    IconGlyph {
                        anchors.verticalCenter: parent.verticalCenter
                        glyph: Theme.icons.link
                        iconSize: 12
                        visible: modelData.linkIcon
                    }
                    ThemedLabel {
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.max(40, list.width - (4 + modelData.indent * 14) - 150)
                        elide: Text.ElideRight
                        tone: "default"
                        text: modelData.id + (modelData.hiddenText ? "  (" + modelData.hiddenText + ")" : "")
                    }
                    ThemedLabel {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: modelData.followsText !== undefined
                        text: modelData.followsText || ""
                    }
                    IconButton {
                        id: whip
                        anchors.verticalCenter: parent.verticalCenter
                        glyph: Theme.icons.linkTwo
                        visible: modelData.kind !== "camera"
                        tooltip: qsTr("Pickwhip: drag this onto another layer to make it this layer's parent.")
                        property bool dragging: false
                        MouseArea {
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.CrossCursor
                            onPressed: root.whipFrom = row.modelData.id
                            onPositionChanged: mouse => {
                                if (!pressed) return
                                root.whipTo = mapToItem(root, mouse.x, mouse.y)
                                root.whipOver = root.indexAt(root.whipTo.y)
                            }
                            onReleased: {
                                const target = root.rows[root.whipOver]
                                const from = root.whipFrom
                                root.whipFrom = ""
                                root.whipOver = -1
                                if (target && target.id !== from)
                                    ctx.run("set_parent", { child: from, parent: target.id })
                            }
                        }
                    }
                    IconButton {
                        anchors.verticalCenter: parent.verticalCenter
                        glyph: Theme.icons.trash
                        tooltip: root.hasChildren(modelData.id) && modelData.kind !== "null"
                                 ? qsTr("Delete. It has children, so it stays as an empty null and they do not move.")
                                 : qsTr("Delete this layer.")
                        onClicked: ctx.run("delete_scene_actor", { actor: modelData.id })
                    }
                }
            }
        }
    }

    // The selected layer's parent, its follow delay and the separate bake action.
    Column {
        id: detail
        width: parent.width
        spacing: Theme.spacingSm
        readonly property var sel: root.rows.find(r => r.id === root.selected) || null
        visible: sel !== null && sel.kind !== "camera"
        readonly property var choices: sel ? (ctx.ask("parentChoices", { child: sel.id }) || []) : []

        ThemedLabel { width: parent.width; elide: Text.ElideRight; tone: "default"; text: detail.sel ? qsTr("Parent of %1").arg(detail.sel.id) : "" }
        ThemedComboBox {
            id: parentBox
            width: parent.width
            model: [qsTr("None")].concat(detail.choices.map(c => c.ok ? c.id : c.id + " — " + c.reason))
            currentIndex: {
                if (!detail.sel || !detail.sel.parent) return 0
                const i = detail.choices.findIndex(c => c.id === detail.sel.parent)
                return i < 0 ? 0 : i + 1
            }
            onActivated: i => {
                if (i === 0) { ctx.run("set_parent", { child: detail.sel.id, mode: "unparent" }); return }
                const c = detail.choices[i - 1]
                if (!c.ok) { ctx.lastError = c.reason; return }
                ctx.run("set_parent", { child: detail.sel.id, parent: c.id })
            }
        }
        SceneField {
            width: parent.width
            visible: !!detail.sel && !!detail.sel.parent
            label: qsTr("Follow delay (frames)")
            tooltip: qsTr("0 follows exactly. A positive number follows that many frames late, which looks like drag; a negative one follows early.")
            value: detail.sel ? detail.sel.offsetFrames : 0
            from: -250; to: 250; step: 1; decimals: 0
            onEdited: v => ctx.run("set_parent", { child: detail.sel.id, parent: detail.sel.parent, offset_frames: v })
        }
        Row {
            spacing: Theme.spacingSm
            ThemedButton {
                visible: !!detail.sel && !!detail.sel.parent
                text: qsTr("Unparent and bake")
                tooltip: qsTr("Cut the link but keep the movement: keys are written for every frame so it looks exactly the same.")
                onClicked: ctx.run("set_parent", { child: detail.sel.id, mode: "bake" })
            }
            ThemedButton {
                visible: !!detail.sel && root.hasChildren(detail.sel.id)
                variant: "ghost"
                text: qsTr("Delete and bake children")
                tooltip: qsTr("Delete this layer after cutting its children free with their movement baked in.")
                onClicked: ctx.run("delete_scene_actor", { actor: detail.sel.id, children: "unparent" })
            }
        }
        Repeater {
            model: detail.sel ? (detail.sel.warnings || []).concat(detail.sel.badges || []) : []
            delegate: ThemedLabel { required property string modelData; width: detail.width; wrapMode: Text.WordWrap; text: "• " + modelData }
        }
    }

    ThemedLabel {
        width: parent.width
        wrapMode: Text.WordWrap
        visible: ctx.lastError !== ""
        color: Theme.destructive
        text: ctx.lastError
    }

    // The pickwhip's line, drawn over everything while it is dragged.
    Shape {
        parent: root
        z: 10
        anchors.fill: parent
        visible: root.whipFrom !== ""
        ShapePath {
            strokeColor: Theme.accent
            strokeWidth: 2
            fillColor: "transparent"
            startX: root.width - 40
            startY: header.height + root.spacing + Math.max(0, root.rows.findIndex(r => r.id === root.whipFrom)) * root.rowH + root.rowH / 2
            PathLine { x: root.whipTo.x; y: root.whipTo.y }
        }
    }
}
