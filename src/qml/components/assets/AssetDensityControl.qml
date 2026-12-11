import QtQuick
import Drift

// Dafin: the small "1 2 3 4 per row" control that first appeared in the Titles header, for every
// asset tab that shows cards. Small and quiet; the hover tip says what it is.
//
// `columns` is 0 until the user picks one: the tab then keeps its own "as many as fit" layout, so
// nothing moves on its own. Picking a number pins it (kept in LayoutMemory assets/<key>/columns);
// picking the pinned number again goes back to `defaultColumns` (0 = automatic).
// A tab reads `columns` and uses it in place of its own count when it is above 0.
Item {
    id: root

    // The tab's id in LayoutMemory (assets/<key>/columns). Empty = nothing is remembered.
    property string key: ""
    // What the tab shows until the user picks: 0 = automatic, Titles = 2.
    property int defaultColumns: 0
    // 0 = automatic, else 1..4. A tab that is told its count from outside may assign it.
    property int columns: root.remembered()

    function remembered() {
        if (root.key.length === 0)
            return root.defaultColumns
        const n = Math.round(LayoutMemory.layoutNumber("assets/" + root.key + "/columns", root.defaultColumns))
        return n >= 1 && n <= 4 ? n : root.defaultColumns
    }

    function pick(n) {
        const next = (n === root.columns && root.defaultColumns !== n) ? root.defaultColumns : n
        root.columns = next
        if (root.key.length > 0)
            LayoutMemory.setLayoutNumber("assets/" + root.key + "/columns", next)
    }

    // As tall as the buttons beside it in a search bar's action row, so it sits level with them.
    implicitWidth: row.width
    implicitHeight: Theme.controlHeight
    width: implicitWidth
    height: implicitHeight
    opacity: enabled ? 1 : 0.4

    Row {
        id: row
        anchors.verticalCenter: parent.verticalCenter
        height: Theme.touchUi ? 30 : 24
        spacing: 1

        Repeater {
            model: [1, 2, 3, 4]
            delegate: Rectangle {
                required property int modelData
                readonly property bool selected: root.columns === modelData
                width: Theme.touchUi ? 32 : 22
                height: row.height
                radius: Theme.radiusSm
                color: selected ? Theme.panelAccent : (densityHover.hovered && root.enabled ? Theme.c.assetsPanel.optionBackgroundHover : "transparent")
                border.width: selected ? 1 : 0
                border.color: Theme.panelBorder
                Text {
                    anchors.centerIn: parent
                    text: parent.modelData
                    color: parent.selected ? Theme.primary : Theme.mutedForeground
                    font.pixelSize: Theme.fontSizeXs
                    font.weight: parent.selected ? Font.DemiBold : Font.Normal
                }
                HoverHandler { id: densityHover; cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor }
                TapHandler { enabled: root.enabled; onTapped: root.pick(parent.modelData) }
                // Made on the first hover or focus, not with the control: there is one of these in
                // every tab and most are never hovered. visible is bound after creation so the
                // reveal delay still applies.
                Loader {
                    id: tipLoader
                    visible: false
                    readonly property bool want: densityHover.hovered && root.enabled
                    property bool made: false
                    onWantChanged: if (want) made = true
                    active: made || want
                    sourceComponent: Component {
                        ThemedToolTip {
                            parent: tipLoader.parent
                            text: parent.selected && root.defaultColumns !== parent.modelData
                                  ? qsTr("%n per row. Click again for automatic.", "", parent.modelData)
                                  : qsTr("%n per row", "", parent.modelData)
                            Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
                        }
                    }
                }
                Accessible.role: Accessible.RadioButton
                Accessible.name: qsTr("%n per row", "", modelData)
                Accessible.checked: selected
            }
        }
    }
}
