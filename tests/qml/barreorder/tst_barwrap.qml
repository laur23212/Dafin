import QtQuick
import QtQuick.Controls.Basic
import QtTest
import Drift

// Wrapping bar rows (BarWrapRow), and long-press reordering across their lines.
Item {
    id: win; width: 600; height: 200
    property var saved: null

    BarReorder {
        id: ctl
        defaults: ({ "all": ["a", "b", "c", "d", "e"] })
        stored: win.saved
        layer: layer
        onSaveRequested: (l) => win.saved = l
    }
    readonly property var items: ({ "a": comp, "b": comp, "c": comp, "d": comp, "e": comp })
    Component { id: comp; Button { width: 40; height: 30 } }

    BarWrapRow {
        id: row; x: 10; y: 10; width: 300; spacing: 4; rowSpacing: 4
        height: implicitHeight
        Component.onCompleted: ctl.registerGroup("all", row)
        Repeater {
            model: ctl.layout["all"]
            delegate: BarSlot { reorder: ctl; group: "all"; items: win.items; anchors.verticalCenter: undefined }
        }
    }

    BarReorderLayer { id: layer; reorder: ctl }

    function slot(id) {
        for (let i = 0; i < row.children.length; ++i)
            if (row.children[i].barItemId === id) return row.children[i]
        return null
    }

    TestCase {
        name: "BarWrapRow"; when: windowShown
        function init() { win.saved = null; row.width = 300; row.mirrored = false; wait(100) }

        function test_oneLineIsCentred() {
            compare(row.implicitWidth, 216)
            compare(row.implicitHeight, 30)
            compare(slot("a").x, 42)
            compare(slot("e").x, 218)
            compare(slot("e").y, 0)
        }

        function test_wrapsIntoEvenLines() {
            row.width = 180 // room for four: three and two, not four and one
            compare(row.implicitHeight, 64)
            compare(slot("c").y, 0)
            compare(slot("d").y, 34)
            compare(slot("a").x, 26)
            compare(slot("d").x, 48)
        }

        function test_narrowerThanOneItem() {
            row.width = 20
            compare(row.implicitHeight, 5 * 30 + 4 * 4)
            compare(slot("e").y, 4 * 34)
        }

        function test_mirrored() {
            row.mirrored = true
            compare(slot("a").x, 218)
            compare(slot("e").x, 42)
        }

        function test_dragToAnotherLine() {
            row.width = 180
            wait(50)
            const a = slot("a"); const e = slot("e")
            mousePress(a.item, 20, 15)
            tryVerify(() => ctl.dragging, 2000)
            const p = e.mapToItem(win, e.width - 4, 15)
            mouseMove(win, p.x - 30, p.y); mouseMove(win, p.x, p.y)
            mouseRelease(win, p.x, p.y)
            tryVerify(() => win.saved !== null)
            compare(win.saved.all, ["b", "c", "d", "e", "a"])
        }
    }
}
