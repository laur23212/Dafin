import QtQuick
import Drift

// Dafin: Filmora's Outline, Shadow, Glow and Background, up front in the Text tab, each behind a
// switch with its colour beside it. They edit the front-most layer of that kind in the title's
// shading stack (the Style page shows the whole stack); a switch with no layer behind it yet
// adds one. Sliders preview while dragged and land as one undo step.
CollapsibleSection {
    id: root
    property var inspector
    width: parent.width
    title: qsTr("Border & shadow")
    tooltip: qsTr("Outline, shadow, glow and background box")
    visible: inspector.hasTextStyle

    readonly property var layers: inspector.layers || []

    function frontLayer(kind) {
        let fallback = null
        for (let i = root.layers.length - 1; i >= 0; --i) {
            const l = root.layers[i]
            if (l.kind !== kind)
                continue
            if (l.enabled !== false)
                return l
            if (!fallback)
                fallback = l
        }
        return fallback
    }
    function layerOn(layer) { return !!layer && layer.enabled !== false }
    function setLayer(layer, patch) {
        if (layer)
            EditorState.setStyleLayer(EditorState.selectedTrack, EditorState.selectedClip, layer.id, patch)
    }
    function previewLayer(layer, patch) {
        if (layer)
            EditorState.previewSetStyleLayer(EditorState.selectedTrack, EditorState.selectedClip, layer.id, patch)
    }
    function switchLayer(kind, on) {
        const layer = root.frontLayer(kind)
        if (layer) {
            root.setLayer(layer, { "enabled": on })
            return
        }
        if (on)
            EditorState.addStyleLayer(EditorState.selectedTrack, EditorState.selectedClip, kind)
    }
    function paintColor(layer, fallback) {
        return layer && layer.paint ? (layer.paint.color || fallback) : fallback
    }

    // One effect: switch, name and colour on a row, its sliders under it while it is on.
    component EffectHeader: Row {
        id: eh
        property string label: ""
        property bool isOn: false
        property string hex: "#ff000000"
        property bool hasColour: true
        signal switched(bool on)
        signal colourPicked(string value)
        width: parent ? parent.width : 200
        height: 30
        spacing: 8
        ThemedSwitch {
            anchors.verticalCenter: parent.verticalCenter
            checked: eh.isOn
            tooltip: eh.isOn ? qsTr("Turn %1 off").arg(eh.label.toLowerCase()) : qsTr("Turn %1 on").arg(eh.label.toLowerCase())
            onToggled: eh.switched(checked)
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(40, eh.width - 64 - (eh.hasColour ? 104 : 0))
            text: eh.label
            elide: Text.ElideRight
            color: Theme.foreground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            font.weight: Font.Medium
        }
        ColorSwatchField {
            visible: eh.hasColour
            width: 96
            anchors.verticalCenter: parent.verticalCenter
            enabled: eh.isOn
            hex: eh.hex
            tooltip: qsTr("%1 colour").arg(eh.label)
            onEdited: value => eh.colourPicked(value)
        }
    }

    // A slider on one field of a layer.
    // (Inline components cannot see this file's ids, so the section is handed in.)
    component LayerValueRow: TextQuickValueRow {
        id: lr
        property var section: null
        property var layerData: null
        property string field: ""
        value: lr.layerData ? (Number(lr.layerData[lr.field]) || 0) : 0
        enabled: !!lr.layerData && lr.layerData.enabled !== false
        onDragStarted: EditorState.beginPreviewDrag(qsTr("Adjust %1").arg(lr.label.toLowerCase()))
        onLive: v => { const p = {}; p[lr.field] = v; lr.section.previewLayer(lr.layerData, p) }
        onDragEnded: EditorState.commitPreviewDrag()
        onCommit: v => { const p = {}; p[lr.field] = v; lr.section.setLayer(lr.layerData, p) }
    }

    // A slider on one value of the text style itself (the background box).
    component StyleValueRow: TextQuickValueRow {
        id: sr
        property var insp: null
        property string key: ""
        value: sr.insp ? (Number(sr.insp.textStyle[sr.key]) || 0) : 0
        onDragStarted: EditorState.beginEditGroup()
        onLive: v => sr.insp.setTextStyleKey(sr.key, v)
        onDragEnded: EditorState.endEditGroup(qsTr("Adjust %1").arg(sr.label.toLowerCase()))
        onCommit: v => sr.insp.setTextStyleKey(sr.key, v)
    }

    // ---- Outline (border) ----
    Column {
        id: outline
        width: parent.width
        spacing: 2
        readonly property var fxLayer: root.frontLayer("stroke")
        readonly property bool isOn: root.layerOn(outline.fxLayer)

        EffectHeader {
            label: qsTr("Border")
            isOn: outline.isOn
            hex: root.paintColor(outline.fxLayer, "#ff000000")
            onSwitched: on => root.switchLayer("stroke", on)
            onColourPicked: value => root.setLayer(outline.fxLayer, { "paint": { "kind": "solid", "color": value } })
        }
        LayerValueRow {
            section: root
            visible: outline.isOn
            layerData: outline.fxLayer
            field: "width"
            label: qsTr("Width")
            to: 40
            stepSize: 0.5
            decimals: 1
            unit: " px"
        }
    }

    // ---- Shadow ----
    Column {
        id: shadow
        width: parent.width
        spacing: 2
        readonly property var fxLayer: root.frontLayer("shadow")
        readonly property bool isOn: root.layerOn(shadow.fxLayer)
        readonly property real ox: shadow.fxLayer ? (Number(shadow.fxLayer.offsetX) || 0) : 0
        readonly property real oy: shadow.fxLayer ? (Number(shadow.fxLayer.offsetY) || 0) : 0
        readonly property real distance: Math.sqrt(ox * ox + oy * oy)
        // 0° points right, 90° down, as the offset is drawn.
        readonly property real angle: {
            const a = Math.atan2(oy, ox) * 180 / Math.PI
            return a < 0 ? a + 360 : a
        }
        function offsets(distance, angle) {
            const r = angle * Math.PI / 180
            return { "offsetX": distance * Math.cos(r), "offsetY": distance * Math.sin(r) }
        }

        EffectHeader {
            label: qsTr("Shadow")
            isOn: shadow.isOn
            hex: root.paintColor(shadow.fxLayer, "#ff000000")
            onSwitched: on => root.switchLayer("shadow", on)
            onColourPicked: value => root.setLayer(shadow.fxLayer, { "paint": { "kind": "solid", "color": value } })
        }
        LayerValueRow {
            section: root
            visible: shadow.isOn
            layerData: shadow.fxLayer
            field: "blur"
            label: qsTr("Blur")
            to: 60
            stepSize: 0.5
            decimals: 1
        }
        TextQuickValueRow {
            visible: shadow.isOn
            label: qsTr("Distance")
            to: 80
            stepSize: 0.5
            decimals: 1
            value: shadow.distance
            onDragStarted: EditorState.beginPreviewDrag(qsTr("Adjust shadow"))
            onLive: v => root.previewLayer(shadow.fxLayer, shadow.offsets(v, shadow.angle))
            onDragEnded: EditorState.commitPreviewDrag()
            onCommit: v => root.setLayer(shadow.fxLayer, shadow.offsets(v, shadow.angle))
        }
        TextQuickValueRow {
            visible: shadow.isOn
            label: qsTr("Angle")
            to: 360
            stepSize: 1
            unit: "°"
            // A shadow with no offset has no direction; keep the usual one.
            value: shadow.distance > 0.01 ? shadow.angle : 90
            onDragStarted: EditorState.beginPreviewDrag(qsTr("Adjust shadow"))
            onLive: v => root.previewLayer(shadow.fxLayer, shadow.offsets(Math.max(shadow.distance, 4), v))
            onDragEnded: EditorState.commitPreviewDrag()
            onCommit: v => root.setLayer(shadow.fxLayer, shadow.offsets(Math.max(shadow.distance, 4), v))
        }
        LayerValueRow {
            section: root
            visible: shadow.isOn
            layerData: shadow.fxLayer
            field: "opacity"
            label: qsTr("Opacity")
            displayScale: 100
            unit: "%"
        }
    }

    // ---- Glow ----
    Column {
        id: glow
        width: parent.width
        spacing: 2
        readonly property var fxLayer: root.frontLayer("glow")
        readonly property bool isOn: root.layerOn(glow.fxLayer)

        EffectHeader {
            label: qsTr("Glow")
            isOn: glow.isOn
            hex: root.paintColor(glow.fxLayer, "#ffffffff")
            onSwitched: on => root.switchLayer("glow", on)
            onColourPicked: value => root.setLayer(glow.fxLayer, { "paint": { "kind": "solid", "color": value } })
        }
        LayerValueRow {
            section: root
            visible: glow.isOn
            layerData: glow.fxLayer
            field: "blur"
            label: qsTr("Size")
            to: 80
            stepSize: 0.5
            decimals: 1
        }
    }

    // ---- Background box ----
    Column {
        id: background
        width: parent.width
        spacing: 2
        readonly property bool isOn: inspector.textStyle.boxEnabled === true

        EffectHeader {
            label: qsTr("Background")
            isOn: background.isOn
            hex: inspector.textStyle.boxColor || "#80000000"
            onSwitched: on => inspector.setTextStyleKey("boxEnabled", on)
            onColourPicked: value => inspector.setTextStyleKey("boxColor", value)
        }
        StyleValueRow {
            insp: root.inspector
            visible: background.isOn
            key: "boxPadding"
            label: qsTr("Padding")
            to: 120
            stepSize: 1
            unit: " px"
        }
        StyleValueRow {
            insp: root.inspector
            visible: background.isOn
            key: "boxRadius"
            label: qsTr("Corners")
            to: 120
            stepSize: 1
            unit: " px"
        }
    }
}
