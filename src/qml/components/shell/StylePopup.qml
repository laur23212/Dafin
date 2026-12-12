pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin's Learn my style menu, opened from the header button: every style (category) in the list,
// the one being learned ticked. Click one to learn in it, × removes it (removeRequested; the button
// asks "are you sure" first), "New style" makes one of your own, and the last button starts or
// stops learning. Same shape as the Workspaces menu.
Popup {
    id: root

    // The button confirms before anything learned is deleted.
    signal removeRequested(string name)

    width: 340
    padding: 0
    modal: true
    dim: false
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    // Leaves the new-style field closed whenever the menu is opened again.
    onOpened: newStyleRow.shown = false
    onClosed: { newStyleRow.shown = false; newStyleField.text = "" }

    function createStyle() {
        if (newStyleField.text.trim().length === 0)
            return
        if (StyleLearner.addStyle(newStyleField.text)) {
            newStyleField.text = ""
            newStyleRow.shown = false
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

        Text {
            x: Theme.spacingLg
            width: root.width - 2 * Theme.spacingLg
            topPadding: Theme.spacingSm
            bottomPadding: Theme.spacingMd
            wrapMode: Text.WordWrap
            text: StyleLearner.learning
                  ? qsTr("Learning your %1 style: %2 edit(s) so far. Pick another style to carry on in it.").arg(StyleLearner.category).arg(StyleLearner.sessionEdits)
                  : qsTr("Pick the style you are about to edit in, then start learning. Each style keeps its own habits and they are never mixed.")
            color: Theme.mutedForeground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }

        Flickable {
            id: listFlick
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
                    model: StyleLearner.categories

                    Rectangle {
                        id: row
                        required property string modelData
                        readonly property bool isCurrent: modelData === StyleLearner.category

                        width: listColumn.width
                        height: 34
                        color: rowArea.containsMouse ? Theme.popoverHover : "transparent"

                        // Under the × button, which takes its own clicks.
                        MouseArea {
                            id: rowArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: StyleLearner.category = row.modelData
                        }

                        IconGlyph {
                            id: tick
                            anchors.left: parent.left
                            anchors.leftMargin: Theme.spacingLg
                            anchors.verticalCenter: parent.verticalCenter
                            glyph: Theme.icons.check
                            iconSize: Theme.iconSizeSm
                            iconColor: Theme.accent
                            opacity: row.isCurrent ? 1 : 0
                        }

                        Text {
                            anchors.left: tick.right
                            anchors.leftMargin: Theme.spacingSm
                            anchors.right: removeButton.left
                            anchors.rightMargin: Theme.spacingSm
                            anchors.verticalCenter: parent.verticalCenter
                            text: row.modelData
                            elide: Text.ElideRight
                            color: Theme.panelForeground
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeSm
                            font.weight: row.isCurrent ? Font.DemiBold : Font.Normal
                        }

                        IconButton {
                            id: removeButton
                            anchors.right: parent.right
                            anchors.rightMargin: Theme.spacingSm
                            anchors.verticalCenter: parent.verticalCenter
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
