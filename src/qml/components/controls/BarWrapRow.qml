import QtQuick
import "BarWrapLayout.js" as Wrap

// A row of bar items that wraps onto more lines, each one centred, when it is narrower than its
// content. Use it like a Row around a Repeater of BarSlots (with anchors.verticalCenter set to
// undefined in the delegate, as this item places them), give it a width, and take its
// implicitHeight. implicitWidth is the width that keeps everything on one line.
Item {
    id: row

    property real spacing: 0
    property real rowSpacing: 0
    // Right to left: the first item goes to the right.
    property bool mirrored: false
    // What BarReorder reads to know which side of an item is "before" it.
    readonly property int effectiveLayoutDirection: mirrored ? Qt.RightToLeft : Qt.LeftToRight

    // The children that take a place, in model order. A Repeater is a child too, with no size.
    readonly property var entries: {
        const out = []
        for (let i = 0; i < children.length; ++i) {
            const child = children[i]
            const inner = child.item !== undefined ? child.item : child
            if (child.width <= 0 || (inner && inner.barVisible === false))
                continue
            out.push({ item: child, width: child.width, height: child.height,
                       order: child.barItemIndex !== undefined ? child.barItemIndex : i })
        }
        out.sort((a, b) => a.order - b.order)
        return out
    }
    readonly property var lineList: Wrap.lines(entries.map(e => e.width), width, spacing)
    readonly property real lineHeight: entries.reduce((h, e) => Math.max(h, e.height), 0)

    implicitWidth: entries.reduce((w, e) => w + e.width, 0) + spacing * Math.max(0, entries.length - 1)
    implicitHeight: lineList.length * lineHeight + rowSpacing * Math.max(0, lineList.length - 1)

    readonly property var placement: {
        const out = []
        for (let l = 0; l < lineList.length; ++l) {
            const line = lineList[l]
            let lineWidth = spacing * (line.length - 1)
            for (const i of line)
                lineWidth += entries[i].width
            let x = (width - lineWidth) / 2
            const top = l * (lineHeight + rowSpacing)
            for (const i of line) {
                const e = entries[i]
                out.push({ item: e.item,
                           x: Math.round(mirrored ? width - x - e.width : x),
                           y: Math.round(top + (lineHeight - e.height) / 2) })
                x += e.width + spacing
            }
        }
        return out
    }

    function place() {
        for (const p of placement) {
            p.item.x = p.x
            p.item.y = p.y
        }
    }

    onPlacementChanged: place()
    Component.onCompleted: place()
}
