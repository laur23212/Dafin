import QtQuick
import Drift

// A hue param (effectToMap's `hue` flag) picked as a colour. When the effect also has
// <prefix>Sat and <prefix>Value params beside <prefix>Hue (chroma key's u_keySat and u_keyValue),
// the swatch carries the whole colour: picking white, grey or black writes saturation and
// brightness and leaves the hue, which such a colour does not have, as it is.
Row {
    property var row
    property int effectIndex: -1
    property var inspector
    // The effect's params (effectToMap), to find the saturation and brightness siblings.
    property var siblingParams: []
    id: hueRow
    visible: row.paramData.type === "float"
             && row.paramData.hue === true
    width: parent.width
    spacing: 8

    function sibling(suffix) {
        const key = String(row.paramData.key || "")
        if (!/hue$/i.test(key))
            return null
        const want = key.slice(0, key.length - 3) + suffix
        const list = siblingParams || []
        for (let i = 0; i < list.length; ++i) {
            if (list[i] && list[i].key === want && list[i].type === "float")
                return list[i]
        }
        return null
    }
    readonly property var satParam: sibling("Sat")
    readonly property var valueParam: sibling("Value")

    function currentValue(data) {
        const keys = (data.keyframes && data.keyframes.points) || []
        const v = keys.length === 0
            ? Number(data.value)
            : EditorState.propertyValueAt(
                  EditorState.selectedTrack, EditorState.selectedClip,
                  data.prop, EditorState.playheadSeconds, data.value)
        return isNaN(v) ? 0 : v
    }
    function currentHue() {
        return currentValue(row.paramData)
    }

    Text {
        // The colour field, with its pick button.
        width: parent.width - 148 - Theme.spacing3xl - 6
        elide: Text.ElideRight
        text: qsTr("Pick %1").arg(row.paramData.label)
        color: Theme.c.effectsHueParam.foregroundMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
        anchors.verticalCenter: parent.verticalCenter
    }
    ColorSwatchField {
        anchors.verticalCenter: parent.verticalCenter
        hex: inspector.hueToHex(hueRow.currentHue(),
                                hueRow.satParam ? hueRow.currentValue(hueRow.satParam) : 1,
                                hueRow.valueParam ? hueRow.currentValue(hueRow.valueParam) : 1)
        tooltip: qsTr("Choose %1").arg(row.paramData.label)
        pickDirect: true
        pickTooltip: qsTr("Pick %1 from the preview").arg(row.paramData.label)
        onPickedFromWindow: (value) => Toasts.success(
            qsTr("%1 is now %2").arg(row.paramData.label).arg("#" + String(value).slice(-6).toUpperCase()))
        onEyedropperStarted: inspector.bypassForEyedropper(effectIndex)
        onEyedropperEnded: EditorState.cancelPreviewDrag()
        onEdited: value => {
            const deg = inspector.hexToHue(value)
            const c = Qt.lighter(value, 1)
            const writes = []
            // Grey has no hue: the hue stays, and with siblings saturation 0 makes it moot.
            if (!isNaN(deg) && Math.abs(deg - hueRow.currentHue()) >= 0.01)
                writes.push([row.paramData.prop, deg])
            if (hueRow.satParam
                && Math.abs(c.hsvSaturation - hueRow.currentValue(hueRow.satParam)) >= 0.002)
                writes.push([hueRow.satParam.prop, c.hsvSaturation])
            if (hueRow.valueParam
                && Math.abs(c.hsvValue - hueRow.currentValue(hueRow.valueParam)) >= 0.002)
                writes.push([hueRow.valueParam.prop, c.hsvValue])
            // The hex field re-emits its own value on focus-out, which must not become an undo
            // step.
            if (writes.length === 0)
                return
            EditorState.beginPreviewDrag(
                qsTr("Edit %1").arg(row.paramData.label))
            for (let i = 0; i < writes.length; ++i)
                EditorState.previewSetClipKeyframe(
                    EditorState.selectedTrack, EditorState.selectedClip,
                    writes[i][0], EditorState.playheadSeconds, writes[i][1])
            EditorState.commitPreviewDrag()
        }
    }
}
