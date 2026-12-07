import QtQuick
import Drift
// The closed combo's warning, for a decoder that runs on the other GPU.
IconGlyph {
    id: glyph

    property var mode: null

    glyph: Theme.icons.warning
    iconSize: Theme.iconSizeSm
    iconColor: Theme.c.previewOptionsDecodeWarning.icon
    visible: glyph.mode !== undefined && glyph.mode.warn === true

    HoverHandler { id: decodeWarnHover }
    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
    // panel and most never show. visible is bound after creation so the reveal delay still applies.
    Loader {
        id: tipLoader
        visible: false
        readonly property bool want: glyph.visible && decodeWarnHover.hovered
        property bool made: false
        onWantChanged: if (want) made = true
        active: made || want
        sourceComponent: Component {
            ThemedToolTip {
                parent: tipLoader.parent
                text: glyph.mode ? glyph.mode.note : ""
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }
}
