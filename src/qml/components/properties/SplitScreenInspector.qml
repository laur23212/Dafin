import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: the Split Screen tab of a split screen clip (AppControllerSplitScreen.cpp), opened when one
// is selected. What each cell shows (media goes in by dropping it onto a cell in the preview, or onto
// the clip in the timeline for the next empty cell), swap or empty a cell, another layout (each cell
// keeps its media), the entrance animation, the border and its colour, and the length. A cell picked
// here or in the preview (EditorState.splitScreenCell) gets Zoom, Horizontal and Vertical sliders that
// place its media inside it, as dragging it in the preview does. Advanced edit opens the cells as a
// timeline of their own, one row per cell, as Filmora's Advanced Split Screen Edit does; a bar over
// the timeline leads back. Every change is one undo step.
Item {
    id: root

    property int clipDataRevision: 0
    readonly property int trackIndex: EditorState.selectedTrack
    readonly property int clipIndex: EditorState.selectedClip
    readonly property var info: {
        void clipDataRevision
        return EditorState.splitScreenInfo(root.trackIndex, root.clipIndex)
    }
    readonly property var cells: root.info.cells || []
    // The cell picked in the preview or in the list below, and how its media sits in it.
    readonly property int pickedCell: {
        void clipDataRevision
        return EditorState.splitScreenCell
    }
    readonly property var view: {
        void clipDataRevision
        if (root.pickedCell < 0)
            return ({})
        return EditorState.splitScreenCellView(root.trackIndex, root.clipIndex, root.pickedCell)
    }
    readonly property bool viewFilled: !!root.view.filled

    function placeCell(zoom, panX, panY, preview) {
        EditorState.setSplitScreenCellView(root.trackIndex, root.clipIndex, root.pickedCell, zoom, panX, panY, preview)
    }
    readonly property var layouts: EditorState.splitScreenLayouts()
    readonly property real borderPx: root.info.borderPx || 0
    // The width the border comes back at when it is switched on again.
    property real lastBorderPx: 6

    height: contentCol.height
    implicitHeight: contentCol.height

    Connections {
        target: EditorState
        function onSelectionChanged() { root.clipDataRevision++ }
        function onTracksChanged() { root.clipDataRevision++ }
        function onSplitScreenCellChanged() { root.clipDataRevision++ }
    }

    onBorderPxChanged: if (root.borderPx > 0) root.lastBorderPx = root.borderPx

    component RowLabel: Text {
        color: Theme.panelForeground
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeSm
        font.weight: Font.DemiBold
        elide: Text.ElideRight
    }

    // A placing slider: one undo step per drag (begin/commitPreviewDrag), a double-click puts it back.
    component PlaceSlider: Row {
        id: placeRow
        property string title: ""
        property real from: 0
        property real to: 1
        property real current: 0
        property real defaultValue: 0
        property bool live: true
        property var formatter: function (v) { return String(v) }
        property string undoText: ""
        signal edited(real value, bool preview)
        width: parent ? parent.width : 0
        spacing: Theme.spacingSm

        Text {
            width: 72
            anchors.verticalCenter: parent.verticalCenter
            text: placeRow.title
            color: placeRow.live ? Theme.panelForeground : Theme.c.transformInspector.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            elide: Text.ElideRight
        }
        ThemedSlider {
            id: placeSlider
            width: parent.width - 72 - 52 - parent.spacing * 2
            anchors.verticalCenter: parent.verticalCenter
            enabled: placeRow.live && !EditorState.playing
            label: placeRow.title
            from: placeRow.from
            to: placeRow.to
            defaultValue: placeRow.defaultValue
            valueFormatter: placeRow.formatter
            Binding on value {
                when: !placeSlider.pressed
                value: placeRow.current
            }
            onPressedChanged: {
                if (pressed)
                    EditorState.beginPreviewDrag(placeRow.undoText)
                else
                    EditorState.commitPreviewDrag()
            }
            onMoved: placeRow.edited(value, true)
            onDefaultRestored: (value) => placeRow.edited(value, false)
        }
        Text {
            width: 52
            anchors.verticalCenter: parent.verticalCenter
            horizontalAlignment: Text.AlignRight
            text: placeRow.formatter(placeSlider.pressed ? placeSlider.value : placeRow.current)
            color: Theme.c.transformInspector.foreground
            font.family: Theme.monoFontFamily
            font.pixelSize: Theme.fontSizeSm
        }
    }

    Column {
        id: contentCol
        width: root.width
        spacing: Theme.spacingLg

        // ----- name ------------------------------------------------------------------------------
        ThemedLabel {
            id: nameLabel
            width: parent.width
            elide: Text.ElideRight
            text: root.info.label || qsTr("Split screen")
            SearchAnchor {
                searchId: "split-screen"
                title: qsTr("Split screen")
                keywords: "split screen layout cells border animation collage grid zoom position move picture"
            }
        }

        ThemedLabel {
            width: parent.width
            size: "sm"
            opacity: 0.8
            wrapMode: Text.WordWrap
            text: qsTr("Drag a video or picture from Media onto a cell in the preview. Click a cell to zoom its picture, and drag the picture to choose what shows.")
        }

        // ----- cells ---------------------------------------------------------------------------
        Column {
            width: parent.width
            spacing: Theme.spacingSm

            RowLabel {
                width: parent.width
                text: qsTr("Cells (%1 of %2 filled)").arg(root.info.filledCount || 0).arg(root.cells.length)
            }

            Repeater {
                model: root.cells

                delegate: Rectangle {
                    id: cellRow
                    required property var modelData
                    required property int index
                    readonly property bool picked: cellRow.index === root.pickedCell
                    width: parent ? parent.width : 0
                    height: 36
                    radius: 4
                    color: Theme.panelSecondaryBg
                    border.width: cellRow.picked ? 2 : 0
                    border.color: Theme.c.effectTemplateCard.accent

                    // A click picks the cell (its media gets the sliders below; the preview outlines it).
                    TapHandler {
                        onTapped: EditorState.splitScreenCell = cellRow.picked ? -1 : cellRow.index
                    }
                    HoverHandler {
                        cursorShape: Qt.PointingHandCursor
                    }

                    Rectangle {
                        id: badge
                        anchors.left: parent.left
                        anchors.leftMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        width: 22
                        height: 22
                        radius: 11
                        color: cellRow.modelData.filled ? Theme.c.effectTemplateCard.accent
                                                        : Qt.rgba(Theme.c.effectTemplateCard.accent.r,
                                                                  Theme.c.effectTemplateCard.accent.g,
                                                                  Theme.c.effectTemplateCard.accent.b, 0.25)
                        Text {
                            anchors.centerIn: parent
                            text: String(cellRow.modelData.number)
                            color: Theme.c.effectTemplateCard.foregroundOnMedia
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeXs
                            font.weight: Font.DemiBold
                        }
                    }

                    Text {
                        anchors.left: badge.right
                        anchors.leftMargin: 8
                        anchors.right: cellButtons.left
                        anchors.rightMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        text: cellRow.modelData.filled ? cellRow.modelData.name : qsTr("Empty — drop media here")
                        color: cellRow.modelData.filled ? Theme.panelForeground : Theme.c.transformInspector.foregroundMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeSm
                        font.italic: !cellRow.modelData.filled
                        elide: Text.ElideMiddle
                    }

                    Row {
                        id: cellButtons
                        anchors.right: parent.right
                        anchors.rightMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2

                        ThemedButton {
                            visible: cellRow.modelData.filled && cellRow.modelData.kind === "video"
                            variant: "ghost"
                            glyph: cellRow.modelData.muted ? Theme.icons.volumeOff : Theme.icons.volumeHigh
                            tooltip: cellRow.modelData.muted ? qsTr("Turn this cell's sound back on") : qsTr("Mute this cell")
                            onClicked: EditorState.setSplitScreenCellMuted(root.trackIndex, root.clipIndex, cellRow.index,
                                                                           !cellRow.modelData.muted)
                        }
                        ThemedButton {
                            visible: cellRow.index > 0
                            variant: "ghost"
                            glyph: Theme.icons.chevronUp
                            tooltip: qsTr("Swap with cell %1").arg(cellRow.index)
                            onClicked: EditorState.swapSplitScreenCells(root.trackIndex, root.clipIndex,
                                                                        cellRow.index, cellRow.index - 1)
                        }
                        ThemedButton {
                            visible: cellRow.modelData.filled
                            variant: "ghost"
                            glyph: Theme.icons.x
                            tooltip: qsTr("Empty this cell")
                            onClicked: EditorState.clearSplitScreenCell(root.trackIndex, root.clipIndex, cellRow.index)
                        }
                    }
                }
            }
        }

        // ----- the picked cell's media: zoom and position ------------------------------------------
        Column {
            visible: root.pickedCell >= 0 && root.viewFilled
            width: parent.width
            spacing: Theme.spacingSm

            Item {
                width: parent.width
                height: Math.max(placeLabel.implicitHeight, fitButton.height)

                RowLabel {
                    id: placeLabel
                    anchors.left: parent.left
                    anchors.right: fitButton.left
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Cell %1 picture").arg(root.pickedCell + 1)
                }
                ThemedButton {
                    id: fitButton
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    variant: "ghost"
                    glyph: Theme.icons.reset
                    text: qsTr("Fit")
                    tooltip: qsTr("Fit to the cell again: centred, no zoom")
                    onClicked: root.placeCell(1, 0, 0, false)
                }
            }

            PlaceSlider {
                undoText: qsTr("Picture placed in cell %1").arg(root.pickedCell + 1)
                title: qsTr("Zoom")
                from: 1
                to: root.view.maxZoom || 5
                defaultValue: 1
                current: root.view.zoom || 1
                formatter: function (v) { return Math.round(v * 100) + "%" }
                onEdited: (value, preview) => root.placeCell(value, root.view.panX || 0, root.view.panY || 0, preview)
            }
            // Pan as the share of the room there is: -100 % shows the picture's right / bottom edge,
            // +100 % its left / top edge. Greyed out where the picture has no room to move that way.
            PlaceSlider {
                undoText: qsTr("Picture placed in cell %1").arg(root.pickedCell + 1)
                title: qsTr("Horizontal")
                from: -1
                to: 1
                defaultValue: 0
                live: (root.view.slackX || 0) > 0.5
                current: root.view.panX || 0
                formatter: function (v) { return Math.round(v * 100) + "%" }
                onEdited: (value, preview) => root.placeCell(root.view.zoom || 1, value, root.view.panY || 0, preview)
            }
            PlaceSlider {
                undoText: qsTr("Picture placed in cell %1").arg(root.pickedCell + 1)
                title: qsTr("Vertical")
                from: -1
                to: 1
                defaultValue: 0
                live: (root.view.slackY || 0) > 0.5
                current: root.view.panY || 0
                formatter: function (v) { return Math.round(v * 100) + "%" }
                onEdited: (value, preview) => root.placeCell(root.view.zoom || 1, root.view.panX || 0, value, preview)
            }
        }

        // ----- layout ----------------------------------------------------------------------------
        Column {
            width: parent.width
            spacing: Theme.spacingSm

            RowLabel {
                width: parent.width
                text: qsTr("Layout")
            }

            Flow {
                width: parent.width
                spacing: 6

                Repeater {
                    model: root.layouts

                    delegate: Rectangle {
                        id: layoutChip
                        required property var modelData
                        readonly property bool current: modelData.id === root.info.layout
                        width: 64
                        height: 36
                        radius: 3
                        color: chipHover.hovered ? Theme.c.effectTemplateCard.backgroundHover
                                                 : Theme.c.effectTemplateCard.background
                        border.width: current ? 2 : 1
                        border.color: current ? Theme.c.effectTemplateCard.accent
                                              : Qt.rgba(Theme.c.effectTemplateCard.accent.r,
                                                        Theme.c.effectTemplateCard.accent.g,
                                                        Theme.c.effectTemplateCard.accent.b, 0.35)

                        SplitScreenThumb {
                            anchors.fill: parent
                            anchors.margins: 3
                            layout: layoutChip.modelData
                            numbered: false
                            playing: chipHover.hovered
                        }

                        HoverHandler {
                            id: chipHover
                            cursorShape: Qt.PointingHandCursor
                        }
                        TapHandler {
                            onTapped: EditorState.setSplitScreenLayout(root.trackIndex, root.clipIndex,
                                                                       layoutChip.modelData.id)
                        }
                        // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
                        // panel and most never show. visible is bound after creation so the reveal delay still applies.
                        Loader {
                            id: tipLoader
                            visible: false
                            readonly property bool want: chipHover.hovered
                            property bool made: false
                            onWantChanged: if (want) made = true
                            active: made || want
                            sourceComponent: Component {
                                ThemedToolTip {
                                    parent: tipLoader.parent
                                    text: layoutChip.current ? layoutChip.modelData.label
                                                             : qsTr("%1 — each cell keeps its media").arg(layoutChip.modelData.label)
                                    Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
                                }
                            }
                        }
                    }
                }
            }
        }

        // ----- animation -----------------------------------------------------------------------
        Row {
            width: parent.width
            spacing: Theme.spacingSm

            ThemedSwitch {
                anchors.verticalCenter: parent.verticalCenter
                tooltip: qsTr("The cells unfold in one after another at the start, as the card shows on hover")
                Binding on checked { value: !!root.info.animate }
                onToggled: EditorState.setSplitScreenAnimation(root.trackIndex, root.clipIndex, checked)
            }
            RowLabel {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Split screen animation")
            }
        }

        // ----- border ----------------------------------------------------------------------------
        Column {
            width: parent.width
            spacing: Theme.spacingSm

            Row {
                width: parent.width
                spacing: Theme.spacingSm

                ThemedSwitch {
                    anchors.verticalCenter: parent.verticalCenter
                    tooltip: qsTr("A line of colour between the cells")
                    Binding on checked { value: root.borderPx > 0 }
                    onToggled: EditorState.setSplitScreenBorder(root.trackIndex, root.clipIndex,
                                                                checked ? Math.max(1, root.lastBorderPx) : 0,
                                                                root.info.borderColor || "#ffffff")
                }
                RowLabel {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Border")
                }
            }

            Row {
                visible: root.borderPx > 0
                width: parent.width
                spacing: Theme.spacingSm

                ThemedSlider {
                    id: borderSlider
                    width: parent.width - borderColour.width - parent.spacing
                    anchors.verticalCenter: parent.verticalCenter
                    label: qsTr("Border width")
                    from: 1
                    to: 40
                    valueFormatter: function (v) { return Math.round(v) + " px" }
                    Binding on value {
                        when: !borderSlider.pressed
                        value: root.borderPx
                    }
                    // One undo step per drag: the width is written when the slider is let go.
                    onPressedChanged: {
                        if (!pressed && Math.round(value) !== Math.round(root.borderPx))
                            EditorState.setSplitScreenBorder(root.trackIndex, root.clipIndex, Math.round(value),
                                                             root.info.borderColor || "#ffffff")
                    }
                }

                ColorSwatchField {
                    id: borderColour
                    anchors.verticalCenter: parent.verticalCenter
                    hex: root.info.borderColor || "#ffffff"
                    tooltip: qsTr("Border colour")
                    onEdited: value => EditorState.setSplitScreenBorder(root.trackIndex, root.clipIndex,
                                                                        root.borderPx, value)
                }
            }
        }

        // ----- length ----------------------------------------------------------------------------
        Row {
            width: parent.width
            spacing: Theme.spacingSm

            RowLabel {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Length")
            }
            ThemedNumberField {
                anchors.verticalCenter: parent.verticalCenter
                width: 96
                from: 0.5
                to: 3600
                step: 0.1
                decimals: 1
                unit: "s"
                value: root.info.durationSeconds || 0
                onEdited: value => EditorState.setSplitScreenDuration(root.trackIndex, root.clipIndex, value)
            }
        }

        // ----- Advanced edit ---------------------------------------------------------------------
        // Filmora's Advanced button: the cells as a timeline of their own. The split screen stays one
        // clip on the main timeline; "Back to main timeline" over the timeline returns.
        Item {
            width: parent.width
            height: advancedButton.height

            ThemedButton {
                id: advancedButton
                anchors.right: parent.right
                variant: "secondary"
                glyph: Theme.icons.layers
                text: qsTr("Advanced edit")
                tooltip: qsTr("Opens the cells as a timeline of their own, one row per cell, to trim them or add effects. The split screen stays one clip; \"Back to main timeline\" above the timeline returns.")
                onClicked: EditorState.openCompositeClip(root.trackIndex, root.clipIndex)
            }
        }
    }
}
