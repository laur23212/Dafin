pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin's Learn my style menu, opened from the header button: every style (category) in the list,
// the one being learned ticked and filled. Click one to learn in it, drag it up or down to reorder,
// × removes it (removeRequested; the button asks "are you sure" first), "New style" makes one of
// your own, and the last button starts or stops learning. Same shape as the Workspaces menu.
Popup {
    id: root

    // The button confirms before anything learned is deleted.
    signal removeRequested(string name)

    // The row being dragged and the place it would land in; -1 while nothing is dragged.
    property int dragFrom: -1
    property int dragTo: -1
    // How far the dragged row is from its own place, in list coordinates.
    property real dragOffset: 0
    // Where the pointer is over the list's visible area, and where in the list it was pressed.
    property real dragPointerY: 0
    property real dragPressY: 0
    readonly property bool dragging: dragFrom >= 0

    width: 340
    padding: 0
    modal: true
    dim: false
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    // Leaves the new-style field closed whenever the menu is opened again, with the current style in view.
    onOpened: { newStyleRow.shown = false; revealCurrent() }
    onClosed: { endDrag(); newStyleRow.shown = false; newStyleField.text = "" }

    function createStyle() {
        if (newStyleField.text.trim().length === 0)
            return
        if (StyleLearner.addStyle(newStyleField.text)) {
            newStyleField.text = ""
            newStyleRow.shown = false
        }
    }

    // Lives here, not in the row: reordering rebuilds the rows, so the one that was clicked is gone
    // before its handler ends. Keeps the list where it was scrolled and the moved style in sight.
    function moveStyle(name, delta) {
        const scrolled = listFlick.contentY
        if (!StyleLearner.moveStyle(name, delta))
            return
        const top = StyleLearner.categories.indexOf(name) * listFlick.rowHeight
        const lowest = Math.max(0, StyleLearner.categories.length * listFlick.rowHeight - listFlick.height)
        listFlick.contentY = Math.max(top + listFlick.rowHeight - listFlick.height,
                                      Math.min(top, scrolled, lowest))
    }

    // The dragged row follows the pointer but stays inside the list; the others make room for it.
    function updateDrag() {
        if (!dragging)
            return
        const last = StyleLearner.categories.length - 1
        const offset = dragPointerY + listFlick.contentY - dragPressY
        dragOffset = Math.max(-dragFrom * listFlick.rowHeight,
                              Math.min((last - dragFrom) * listFlick.rowHeight, offset))
        dragTo = dragFrom + Math.round(dragOffset / listFlick.rowHeight)
    }

    function endDrag() {
        dragFrom = -1
        dragTo = -1
        dragOffset = 0
    }

    // How far a row that is not being dragged steps aside.
    function shiftFor(index) {
        if (!dragging)
            return 0
        if (index > dragFrom && index <= dragTo)
            return -listFlick.rowHeight
        if (index < dragFrom && index >= dragTo)
            return listFlick.rowHeight
        return 0
    }

    // The keyboard way to reorder: the row's grip keeps the focus after the list is rebuilt.
    function moveStyleByKey(name, delta) {
        moveStyle(name, delta)
        Qt.callLater(() => {
            const row = styleRows.itemAt(StyleLearner.categories.indexOf(name))
            if (row)
                row.focusGrip()
        })
    }

    // Scrolls the list just far enough to show the current style, which is the one being learned.
    function revealCurrent() {
        const index = StyleLearner.categories.indexOf(StyleLearner.category)
        if (index < 0)
            return
        const top = index * listFlick.rowHeight
        const lowest = Math.max(0, StyleLearner.categories.length * listFlick.rowHeight - listFlick.height)
        listFlick.contentY = Math.max(0, top + listFlick.rowHeight - listFlick.height,
                                      Math.min(top, listFlick.contentY, lowest))
    }

    // After the list has been rebuilt and laid out.
    Connections {
        target: StyleLearner
        enabled: root.opened
        function onLearningChanged() { Qt.callLater(root.revealCurrent) }
        function onCategoryChanged() { Qt.callLater(root.revealCurrent) }
        // A rebuilt list no longer holds the row that was being dragged.
        function onCategoriesChanged() { root.endDrag() }
    }

    // Scrolls a long list while a row is held at its top or bottom edge.
    Timer {
        interval: 16
        repeat: true
        running: root.dragging
        onTriggered: {
            const edge = listFlick.rowHeight / 2
            const step = root.dragPointerY < edge ? -4
                       : root.dragPointerY > listFlick.height - edge ? 4 : 0
            const lowest = Math.max(0, listFlick.contentHeight - listFlick.height)
            const next = Math.max(0, Math.min(lowest, listFlick.contentY + step))
            if (next === listFlick.contentY)
                return
            listFlick.contentY = next
            root.updateDrag()
        }
    }

    // The "recording" dot: it pulses while the menu is open, so learning is seen to be running.
    component LiveDot: Rectangle {
        implicitWidth: 8
        implicitHeight: 8
        radius: 4
        color: Theme.accentOnPanel

        SequentialAnimation on opacity {
            running: StyleLearner.learning && root.visible && Theme.durationBase > 0
            loops: Animation.Infinite
            alwaysRunToEnd: true
            NumberAnimation { from: 1.0; to: 0.25; duration: 700; easing.type: Easing.InOutSine }
            NumberAnimation { from: 0.25; to: 1.0; duration: 700; easing.type: Easing.InOutSine }
        }
    }

    background: Rectangle {
        color: Theme.c.notificationsPopup.background
        border.width: Theme.c.notificationsPopup.borderWidth
        border.color: Theme.c.notificationsPopup.border
        radius: Theme.c.notificationsPopup.radius
    }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: Theme.durationBase; easing.type: Theme.easing }
            NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: Theme.durationBase; easing.type: Theme.easing }
        }
    }
    exit: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: Theme.durationFast; easing.type: Theme.easing }
            NumberAnimation { property: "scale"; from: 1.0; to: 0.96; duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    contentItem: Column {
        spacing: 0
        topPadding: Theme.spacingLg
        bottomPadding: Theme.spacingLg

        Row {
            x: Theme.spacingLg
            spacing: Theme.spacingMd

            IconGlyph {
                anchors.verticalCenter: parent.verticalCenter
                glyph: Theme.icons.wand
                iconSize: Theme.iconSizeMd
                iconColor: Theme.panelForeground
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Learn my style")
                color: Theme.panelForeground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBase
                font.weight: Font.Medium
            }
        }

        // While learning: says so, and in which style.
        Item {
            width: root.width
            height: learningBanner.height + Theme.spacingSm
            visible: StyleLearner.learning

            Rectangle {
                id: learningBanner
                x: Theme.spacingLg
                y: Theme.spacingSm
                width: parent.width - 2 * Theme.spacingLg
                height: bannerText.implicitHeight + 2 * Theme.spacingSm
                radius: Theme.c.iconButton.radius
                color: Qt.alpha(Theme.accentOnPanel, 0.18)
                Accessible.role: Accessible.StaticText
                Accessible.name: bannerText.text

                LiveDot {
                    id: bannerDot
                    anchors.left: parent.left
                    anchors.leftMargin: Theme.spacingMd
                    anchors.verticalCenter: parent.verticalCenter
                }

                Text {
                    id: bannerText
                    anchors.left: bannerDot.right
                    anchors.leftMargin: Theme.spacingMd
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.spacingMd
                    anchors.verticalCenter: parent.verticalCenter
                    wrapMode: Text.WordWrap
                    text: qsTr("Dafin is now learning your %1 style").arg(StyleLearner.category)
                    color: Theme.panelForeground
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeSm
                    font.weight: Font.DemiBold
                }
            }
        }

        Text {
            x: Theme.spacingLg
            width: root.width - 2 * Theme.spacingLg
            topPadding: Theme.spacingSm
            bottomPadding: Theme.spacingMd
            wrapMode: Text.WordWrap
            text: StyleLearner.learning
                  ? qsTr("%1 edit(s) so far. Pick another style to carry on in it.").arg(StyleLearner.sessionEdits)
                  : qsTr("Pick the style you are about to edit in, then start learning. Each style keeps its own habits and they are never mixed.")
            color: Theme.mutedForeground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }

        Flickable {
            id: listFlick
            readonly property int rowHeight: 34
            width: root.width
            height: Math.min(listColumn.implicitHeight, 272)
            contentWidth: width
            contentHeight: listColumn.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: AppScrollBar { }

            Column {
                id: listColumn
                width: listFlick.width

                Repeater {
                    id: styleRows
                    model: StyleLearner.categories

                    Rectangle {
                        id: row
                        required property string modelData
                        required property int index
                        readonly property bool isCurrent: modelData === StyleLearner.category
                        readonly property bool isLearning: isCurrent && StyleLearner.learning
                        readonly property bool isDragged: index === root.dragFrom

                        function focusGrip() { grip.forceActiveFocus(Qt.TabFocusReason) }

                        width: listColumn.width
                        height: listFlick.rowHeight
                        color: isDragged || (rowArea.containsMouse && !isCurrent && !root.dragging)
                               ? Theme.popoverHover : "transparent"
                        z: isDragged ? 1 : 0
                        // Moved with a transform: the Column owns each row's y.
                        transform: Translate {
                            y: row.isDragged ? root.dragOffset : root.shiftFor(row.index)
                            Behavior on y {
                                enabled: root.dragging && !row.isDragged
                                NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
                            }
                        }
                        Accessible.role: Accessible.ListItem
                        Accessible.name: isLearning ? qsTr("%1, learning").arg(modelData) : modelData
                        Accessible.selected: isCurrent

                        // The current style: a tinted, outlined pill. accentOnPanel reads on light
                        // and dark panels alike; Theme.accent is only a surface shade.
                        Rectangle {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.spacingSm
                            anchors.rightMargin: Theme.spacingSm
                            anchors.topMargin: 1
                            anchors.bottomMargin: 1
                            visible: row.isCurrent
                            radius: Theme.c.iconButton.radius
                            color: Qt.alpha(Theme.accentOnPanel, rowArea.containsMouse ? 0.26 : 0.18)
                            border.width: 1
                            border.color: Theme.accentOnPanel
                        }

                        // Under the row's buttons, which take their own clicks.
                        MouseArea {
                            id: rowArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: root.dragging ? Qt.ClosedHandCursor : Qt.PointingHandCursor
                            // Otherwise the list takes the gesture as a scroll.
                            preventStealing: true

                            // Set once a press has turned into a drag, so letting go picks nothing.
                            property bool dragged: false

                            onPressed: mouse => {
                                dragged = false
                                root.dragPressY = mapToItem(listColumn, mouse.x, mouse.y).y
                            }
                            onPositionChanged: mouse => {
                                if (!pressed)
                                    return
                                const y = mapToItem(listFlick, mouse.x, mouse.y).y
                                if (!dragged) {
                                    if (Math.abs(y + listFlick.contentY - root.dragPressY)
                                            < Application.styleHints.startDragDistance)
                                        return
                                    dragged = true
                                    root.dragTo = row.index
                                    root.dragFrom = row.index
                                }
                                root.dragPointerY = y
                                root.updateDrag()
                            }
                            onReleased: {
                                if (!root.dragging)
                                    return
                                const delta = root.dragTo - root.dragFrom
                                root.endDrag()
                                if (delta !== 0)
                                    root.moveStyle(row.modelData, delta)
                            }
                            onCanceled: root.endDrag()
                            onClicked: if (!dragged) StyleLearner.category = row.modelData
                        }

                        IconGlyph {
                            id: tick
                            anchors.left: parent.left
                            anchors.leftMargin: Theme.spacingLg
                            anchors.verticalCenter: parent.verticalCenter
                            glyph: Theme.icons.check
                            iconSize: Theme.iconSizeSm
                            iconColor: Theme.accentOnPanel
                            opacity: row.isCurrent ? 1 : 0
                        }

                        Text {
                            anchors.left: tick.right
                            anchors.leftMargin: Theme.spacingSm
                            anchors.right: row.isLearning ? learningTag.left : rowButtons.left
                            anchors.rightMargin: Theme.spacingSm
                            anchors.verticalCenter: parent.verticalCenter
                            text: row.modelData
                            elide: Text.ElideRight
                            color: Theme.panelForeground
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeSm
                            font.weight: row.isCurrent ? Font.DemiBold : Font.Normal
                        }

                        Row {
                            id: learningTag
                            visible: row.isLearning
                            anchors.right: rowButtons.left
                            anchors.rightMargin: Theme.spacingSm
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: Theme.spacingSm

                            LiveDot {
                                anchors.verticalCenter: parent.verticalCenter
                            }

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("Learning")
                                color: Theme.panelForeground
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeXs
                                font.weight: Font.Medium
                            }
                        }

                        Row {
                            id: rowButtons
                            anchors.right: parent.right
                            anchors.rightMargin: Theme.spacingMd
                            anchors.verticalCenter: parent.verticalCenter

                            // Shows that the row can be dragged. It takes no clicks of its own, so
                            // a press here drags the row like anywhere else on it.
                            Item {
                                id: grip
                                width: removeButton.implicitWidth
                                height: removeButton.implicitHeight
                                activeFocusOnTab: true
                                Accessible.role: Accessible.Button
                                Accessible.name: qsTr("Reorder %1 with the Up and Down keys").arg(row.modelData)
                                Keys.onUpPressed: root.moveStyleByKey(row.modelData, -1)
                                Keys.onDownPressed: root.moveStyleByKey(row.modelData, 1)

                                Rectangle {
                                    anchors.fill: parent
                                    visible: grip.activeFocus
                                    color: "transparent"
                                    radius: Theme.c.iconButton.radius
                                    border.width: 1
                                    border.color: Theme.accentOnPanel
                                }

                                IconGlyph {
                                    anchors.centerIn: parent
                                    glyph: Theme.icons.gripVertical
                                    iconSize: Theme.iconSizeSm
                                    iconColor: Theme.mutedForeground
                                }

                                HoverHandler {
                                    cursorShape: root.dragging ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                }
                            }

                            // Keeps its room when hidden, so the grips line up on every row.
                            Item {
                                width: removeButton.implicitWidth
                                height: removeButton.implicitHeight

                                // A press here never picks or drags the style.
                                MouseArea {
                                    anchors.fill: parent
                                }

                                IconButton {
                                    id: removeButton
                                    glyph: Theme.icons.x
                                    variant: "ghost"
                                    iconSize: Theme.iconSizeSm
                                    // "general" is what learning falls back to, so it always stays.
                                    visible: StyleLearner.canRemoveStyle(row.modelData)
                                    tooltip: qsTr("Remove this style")
                                    onClicked: {
                                        root.close()
                                        root.removeRequested(row.modelData)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        Item { width: 1; height: Theme.spacingSm }

        // "New style": a button that turns into a name field.
        Item {
            id: newStyleRow
            property bool shown: false
            x: Theme.spacingLg
            width: root.width - 2 * Theme.spacingLg
            height: newStyleButton.height

            onShownChanged: if (shown) newStyleField.forceActiveFocus()

            ThemedButton {
                id: newStyleButton
                width: parent.width
                variant: "secondary"
                glyph: Theme.icons.plus
                text: qsTr("New style")
                visible: !newStyleRow.shown
                onClicked: newStyleRow.shown = true
            }

            Row {
                anchors.fill: parent
                spacing: Theme.spacingSm
                visible: newStyleRow.shown

                ThemedTextField {
                    id: newStyleField
                    width: parent.width - createButton.width - parent.spacing
                    anchors.verticalCenter: parent.verticalCenter
                    placeholderText: qsTr("Name your style, press Enter")
                    Accessible.name: qsTr("New style name")
                    onAccepted: root.createStyle()
                    Keys.onEscapePressed: event => { newStyleRow.shown = false; text = ""; event.accepted = true }
                }

                ThemedButton {
                    id: createButton
                    anchors.verticalCenter: parent.verticalCenter
                    variant: "primary"
                    text: qsTr("Create")
                    enabled: newStyleField.text.trim().length > 0
                    onClicked: root.createStyle()
                }
            }
        }

        Item { width: 1; height: Theme.spacingSm }

        Row {
            x: Theme.spacingLg
            spacing: Theme.spacingSm

            ThemedButton {
                width: (root.width - 2 * Theme.spacingLg - parent.spacing) / 2
                variant: StyleLearner.learning ? "secondary" : "primary"
                text: StyleLearner.learning ? qsTr("Stop and save") : qsTr("Start learning")
                onClicked: StyleLearner.toggle()
            }

            ThemedButton {
                width: (root.width - 2 * Theme.spacingLg - parent.spacing) / 2
                variant: "ghost"
                text: qsTr("Done")
                onClicked: root.close()
            }
        }
    }
}
