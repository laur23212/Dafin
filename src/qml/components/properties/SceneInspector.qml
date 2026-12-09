import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: the Template tab of a Scene Title (docs/scene-titles.md), keyboard shortcut titles
// included. Every text the title shows is a field here: its params (title, shortcut, footer…) and
// the fixed words of the design ("WINDOWS" over the keys), then its other settings (numbers,
// choices, colours). Each change is one undo step. The same texts can be edited in place on the
// preview with a double-click.
Item {
    id: root

    property int clipDataRevision: 0
    readonly property int track: EditorState.selectedTrack
    readonly property int clip: EditorState.selectedClip
    readonly property var params: {
        void clipDataRevision
        return EditorState.sceneParams(root.track, root.clip)
    }
    // Dafin: a motion graphic's clip (MgClipInspector) shows its pinned controls only: no fixed words, no shapes.
    property bool paramsOnly: false
    // Fixed words of the design, which have no param until their first edit.
    readonly property var literals: {
        void clipDataRevision
        if (root.paramsOnly)
            return []
        return EditorState.sceneTextSlots(root.track, root.clip).filter(s => s.kind === "literal")
    }
    readonly property var textParams: params.filter(p => p.type === "text")
    readonly property var otherParams: params.filter(p => p.type !== "text")
    readonly property bool changed: params.some(p => JSON.stringify(p.value) !== JSON.stringify(p["default"]))
    property string lastError: ""

    function setParam(id, value) {
        const r = EditorState.setSceneParam(root.track, root.clip, id, value)
        root.lastError = r.ok ? "" : (r.error || "")
    }
    function setLiteral(slotId, text) {
        const r = EditorState.setSceneTextSlot(root.track, root.clip, slotId, text)
        root.lastError = r.ok ? "" : (r.error || "")
    }
    function hexOf(v) {
        if (typeof v === "string" && /^#[0-9a-fA-F]{6}$/.test(v))
            return v
        if (Array.isArray(v) && v.length >= 3) {
            const h = n => ("0" + Math.max(0, Math.min(255, Math.round(n))).toString(16)).slice(-2)
            return "#" + h(v[0]) + h(v[1]) + h(v[2])
        }
        return "#ffffff"
    }
    // The swatch hands back Qt's colour string (#aarrggbb with alpha); a scene colour is #rrggbb.
    function sceneHex(value) {
        const c = Qt.color(value)
        const h = n => ("0" + Math.round(n * 255).toString(16)).slice(-2)
        return "#" + h(c.r) + h(c.g) + h(c.b)
    }

    height: contentCol.height
    implicitHeight: contentCol.height

    Connections {
        target: EditorState
        function onSelectionChanged() { root.clipDataRevision++ }
        function onTracksChanged() { root.clipDataRevision++ }
    }

    // One text field: committed when you leave it, or after a short pause in typing.
    component TextRow: Column {
        id: textRow
        property string label
        property string stored
        signal commitText(string text)
        width: contentCol.width
        spacing: 4
        Text {
            width: parent.width
            elide: Text.ElideRight
            text: textRow.label
            color: Theme.c.pdfInspector.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
        ThemedTextArea {
            id: area
            width: parent.width
            wrapMode: TextEdit.Wrap
            function commit() {
                pause.stop()
                if (text !== textRow.stored)
                    textRow.commitText(text)
            }
            Component.onCompleted: text = textRow.stored
            Connections {
                target: textRow
                function onStoredChanged() {
                    if (!area.activeFocus)
                        area.text = textRow.stored
                }
            }
            onTextChanged: if (activeFocus) pause.restart()
            onActiveFocusChanged: if (!activeFocus) commit()
            Timer {
                id: pause
                interval: 900
                onTriggered: area.commit()
            }
        }
    }

    Column {
        id: contentCol
        width: root.width
        spacing: Theme.spacingLg

        Column {
            width: parent.width
            spacing: Theme.spacingSm

            ThemedLabel {
                width: parent.width
                elide: Text.ElideRight
                text: (EditorState.clipAt(root.track, root.clip) || {}).name || qsTr("Scene title")
            }
            ThemedLabel {
                width: parent.width
                size: "sm"
                opacity: 0.8
                wrapMode: Text.WordWrap
                text: qsTr("Tip: double-click a text or a key on the preview to edit it there.")
            }
            ThemedLabel {
                width: parent.width
                size: "sm"
                wrapMode: Text.WordWrap
                visible: root.lastError !== ""
                color: Theme.destructive
                text: root.lastError
            }
        }

        // ----- texts -------------------------------------------------------------------------
        Column {
            width: parent.width
            spacing: Theme.spacingMd

            Repeater {
                model: root.textParams.length
                delegate: TextRow {
                    required property int index
                    readonly property var p: root.textParams[index] || ({})
                    label: p.label || p.id || ""
                    stored: String(p.value === undefined ? "" : p.value)
                    onCommitText: text => root.setParam(p.id, text)
                }
            }
            Repeater {
                model: root.literals.length
                delegate: TextRow {
                    required property int index
                    readonly property var s: root.literals[index] || ({})
                    label: s.label || ""
                    stored: s.value || ""
                    onCommitText: text => root.setLiteral(s.id, text)
                }
            }
            ThemedLabel {
                width: parent.width
                size: "sm"
                opacity: 0.8
                visible: root.textParams.length === 0 && root.literals.length === 0
                text: qsTr("This title has no texts to edit.")
            }
        }

        // ----- other settings ----------------------------------------------------------------
        Column {
            width: parent.width
            spacing: Theme.spacingMd
            visible: root.otherParams.length > 0

            Repeater {
                model: root.otherParams.length
                delegate: Column {
                    id: row
                    required property int index
                    readonly property var p: root.otherParams[index] || ({})
                    width: contentCol.width
                    spacing: 4

                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: row.p.label || row.p.id || ""
                        color: Theme.c.pdfInspector.foregroundMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeXs
                    }

                    ThemedNumberField {
                        visible: row.p.type === "number" || row.p.type === "int"
                        width: parent.width
                        from: row.p.min !== undefined ? Number(row.p.min) : -1e9
                        to: row.p.max !== undefined ? Number(row.p.max) : 1e9
                        decimals: row.p.type === "int" ? 0 : 2
                        readonly property real stored: Number(row.p.value) || 0
                        onStoredChanged: if (!activeFocus) value = stored
                        Component.onCompleted: value = stored
                        onEdited: v => root.setParam(row.p.id, row.p.type === "int" ? Math.round(v) : v)
                    }

                    ThemedComboBox {
                        visible: row.p.type === "enum"
                        width: parent.width
                        model: row.p.options || []
                        currentIndex: Math.max(0, (row.p.options || []).indexOf(String(row.p.value)))
                        onActivated: i => root.setParam(row.p.id, (row.p.options || [])[i])
                    }

                    ColorSwatchField {
                        visible: row.p.type === "color"
                        hex: row.p.type === "color" ? root.hexOf(row.p.value) : "#ffffff"
                        tooltip: qsTr("Choose %1").arg(row.p.label || qsTr("colour"))
                        onEdited: value => root.setParam(row.p.id, root.sceneHex(value))
                    }
                }
            }
        }

        // Dafin: the shapes of the title (Pen tool, presets, operators).
        ScenePathsPanel { visible: !root.paramsOnly; width: parent.width }

        ThemedButton {
            visible: root.changed
            variant: "ghost"
            glyph: Theme.icons.reset
            text: qsTr("Reset all")
            tooltip: qsTr("Back to the title's own texts and values")
            onClicked: EditorState.resetSceneParams(root.track, root.clip)
        }
    }
}
