import QtQuick
import Drift

// Dafin: the brush controls of a brush effect (Blur Brush, Lighten Brush, Darken Brush) inside its
// card in the Effects tab. The effect only acts where it is painted, so this is where the painting
// is turned on and off and the brush is set; the painting itself happens on the preview with the
// mask brush's overlay, cursor and shortcuts (MaskingController's effect paint).
//
// Each brush effect keeps its own painted area, so a clip can carry several of them and this
// section always speaks for the one card it sits in.
Column {
    id: section

    // The index of this effect in the clip's stack, and whether anything is painted yet.
    required property int effectIndex
    required property bool painted

    // Bound to the properties, not to paintingEffect(), so turning painting on or off anywhere
    // (the preview, another card, a tool change) shows here at once.
    readonly property bool painting: EditorState.masking.effectPaint
                                     && EditorState.masking.effectPaintIndex === section.effectIndex

    spacing: Theme.spacingSm

    function startPainting() {
        EditorState.masking.beginEffectPaint(EditorState.selectedTrack, EditorState.selectedClip,
                                             section.effectIndex)
    }

    Row {
        width: parent.width
        spacing: Theme.spacingSm

        ThemedSwitch {
            id: paintSwitch
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Paint")
            Binding on checked {
                value: section.painting
            }
            onToggled: {
                if (checked)
                    section.startPainting()
                else
                    EditorState.masking.endEffectPaint()
            }
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - paintSwitch.width - parent.spacing
            wrapMode: Text.WordWrap
            text: section.painting
                  ? qsTr("Paint on the preview where this should apply. Right-drag erases; [ and ] change the brush size.")
                  : (section.painted ? qsTr("Paint — turn it on to change the painted area.")
                                     : qsTr("Paint — turn it on, then paint where this should apply."))
            color: Theme.c.transformInspector.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
    }

    // The brush settings are the mask brush's own, so a brush set here is the brush Draw Mask
    // uses and the ring on the preview is the same one.
    BrushOptionsPanel {
        width: parent.width
        title: qsTr("Effect brush")
    }

    Row {
        spacing: Theme.spacingSm

        ThemedToggleButton {
            text: qsTr("Brush")
            glyph: Theme.icons.brush
            tooltip: qsTr("Paint where the effect applies (left-drag)")
            checked: !EditorState.masking.brushErase
            onClicked: {
                if (!section.painting)
                    section.startPainting()
                EditorState.masking.brushErase = false
            }
        }
        ThemedToggleButton {
            text: qsTr("Eraser")
            glyph: Theme.icons.eraser
            tooltip: qsTr("Take the effect back off what you paint (left-drag). Right-drag erases with the brush too")
            checked: EditorState.masking.brushErase
            onClicked: {
                if (!section.painting)
                    section.startPainting()
                EditorState.masking.brushErase = true
            }
        }
        ThemedButton {
            text: qsTr("Fill")
            variant: "secondary"
            tooltip: qsTr("Apply the effect to the whole clip, then erase where it should not")
            onClicked: {
                if (!section.painting)
                    section.startPainting()
                EditorState.masking.effectBrushFill(false)
            }
        }
        ThemedButton {
            text: qsTr("Clear")
            variant: "secondary"
            enabled: section.painted
            tooltip: qsTr("Empty the painted area")
            onClicked: {
                if (!section.painting)
                    section.startPainting()
                EditorState.masking.effectBrushFill(true)
            }
        }
    }
}
