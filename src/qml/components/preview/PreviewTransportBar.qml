import QtQuick
import Drift
import "../controls/BarWrapLayout.js" as Wrap

// The strip under the preview that is always there: timecode, transport and fullscreen. Everything
// else lives in the preview's OSD. On a wide panel it is one line with the transport centred; on a
// narrower one the groups stack and then wrap, so no control is ever cut off. The bar grows taller
// (implicitHeight) and the picture above gives up the room. Every control can be moved by long-press
// dragging.
Item {
    id: bar

    property int projectFps: 30
    property real currentSeconds: 0
    property real durationSeconds: 0
    property bool fullscreen: false
    // The PreviewPanel, for the gear menu (zoom, safe zones, ruler, size dialog).
    property var panel: null
    // Formats seconds as the panel's timecode.
    property var formatTimecode: function (seconds) { return "" }
    signal fullscreenRequested()

    function withShortcut(label, actionId) {
        const key = EditorState.shortcutFor(actionId)
        return key.length > 0 ? qsTr("%1 (%2)").arg(label).arg(key) : label
    }

    readonly property real sideMargin: width < Theme.previewTransportButtonSize * 8
                                       ? Theme.spacingSm : Theme.spacing2xl + Theme.spacingSm
    readonly property real availableWidth: Math.max(0, width - sideMargin * 2)
    readonly property string arrangement: Wrap.arrange(startRow.implicitWidth, transportRow.implicitWidth,
                                                       endRow.implicitWidth, availableWidth, Theme.spacingLg)
    readonly property bool mirrored: Qt.application.layoutDirection === Qt.RightToLeft

    implicitHeight: content.height + Theme.previewTransportPadding * 2

    ThemeSlot {
        anchors.fill: parent
        z: -1
        slot: "PreviewTransportBarBackground"
        control: bar
        fallback: Component {
            Rectangle {
                anchors.fill: parent
                color: Theme.c.previewTransportBar.background
            }
        }
    }

    // Long-press any control and drag it to rearrange the strip (see BarReorder).
    BarReorder {
        id: transportReorder
        defaults: ({
            "start": ["timecode"],
            "transport": ["goToStart", "rewind", "stepBack", "play", "stepForward", "loop",
                          "fastForward", "goToEnd"],
            "end": ["gear", "screenshot", "volume", "fullscreen"]
        })
        stored: EditorState.preferences.barLayouts["transport"]
        layer: reorderLayer
        onSaveRequested: (layout) => EditorState.preferences.setBarLayout("transport", layout)
    }

    readonly property var barItems: ({
        "timecode": timecodeComponent,
        "goToStart": goToStartComponent,
        "rewind": rewindComponent,
        "stepBack": stepBackComponent,
        "play": playComponent,
        "stepForward": stepForwardComponent,
        "loop": loopComponent,
        "fastForward": fastForwardComponent,
        "goToEnd": goToEndComponent,
        "gear": gearComponent,
        "screenshot": screenshotComponent,
        "volume": volumeComponent,
        "fullscreen": fullscreenComponent
    })

    Component {
        id: timecodeComponent
        PreviewTransportTimecode {
            availableWidth: bar.availableWidth
            projectFps: bar.projectFps
            currentSeconds: bar.currentSeconds
            durationSeconds: bar.durationSeconds
            formatTimecode: bar.formatTimecode
        }
    }
    Component {
        id: goToStartComponent
        PreviewTransportGoToStartButton {
            shortcutTip: bar.withShortcut(qsTr("Go to start"), "goToStart")
        }
    }
    Component { id: rewindComponent; PreviewTransportRewindButton { } }
    Component {
        id: stepBackComponent
        PreviewTransportStepBackButton {
            shortcutTip: bar.withShortcut(qsTr("Previous frame"), "stepBack")
        }
    }
    Component { id: playComponent; PreviewTransportPlayButton { } }
    Component {
        id: stepForwardComponent
        PreviewTransportStepForwardButton {
            shortcutTip: bar.withShortcut(qsTr("Next frame"), "stepForward")
        }
    }
    Component { id: loopComponent; PreviewTransportLoopButton { } }
    Component { id: fastForwardComponent; PreviewTransportFastForwardButton { } }
    Component {
        id: goToEndComponent
        PreviewTransportGoToEndButton {
            shortcutTip: bar.withShortcut(qsTr("Go to end"), "goToEnd")
        }
    }
    Component { id: volumeComponent; PreviewTransportVolumeButton { } }
    Component { id: screenshotComponent; PreviewTransportScreenshotButton { } }
    Component { id: gearComponent; PreviewTransportGearButton { panel: bar.panel } }
    Component {
        id: fullscreenComponent
        PreviewTransportFullscreenButton {
            fullscreen: bar.fullscreen
            onFullscreenRequested: bar.fullscreenRequested()
        }
    }

    Item {
        id: content
        x: bar.sideMargin
        y: Theme.previewTransportPadding
        width: bar.availableWidth
        height: {
            if (bar.arrangement === "row")
                return Math.max(Theme.previewTransportButtonSize, startRow.implicitHeight,
                                transportRow.implicitHeight, endRow.implicitHeight)
            if (bar.arrangement === "split")
                return below + Math.max(startRow.implicitHeight, endRow.implicitHeight)
            return endTop + endRow.implicitHeight
        }

        // Where the lines under the transport begin, and where the end group begins when stacked.
        readonly property real below: transportRow.implicitHeight > 0
                                      ? transportRow.implicitHeight + Theme.spacingXs : 0
        readonly property real endTop: below + (startRow.implicitHeight > 0
                                                ? startRow.implicitHeight + Theme.spacingXs : 0)

        function groupWidth(natural, isTransport) {
            if (bar.arrangement === "stack" || (bar.arrangement === "split" && isTransport))
                return width
            return natural
        }

        function groupX(group, groupWidth) {
            let x = 0
            if (bar.arrangement === "row") {
                if (group === "end")
                    x = width - groupWidth
                else if (group === "transport")
                    x = (startRow.implicitWidth + width - endRow.implicitWidth - groupWidth) / 2
            } else if (bar.arrangement === "split" && group === "end") {
                x = width - groupWidth
            }
            return Math.round(bar.mirrored ? width - x - groupWidth : x)
        }

        function groupY(group, groupHeight) {
            if (bar.arrangement === "row")
                return Math.round((height - groupHeight) / 2)
            if (group === "transport")
                return 0
            if (bar.arrangement === "split")
                return Math.round(below + (height - below - groupHeight) / 2)
            return group === "start" ? below : endTop
        }

        BarWrapRow {
            id: startRow
            spacing: Theme.spacingXs
            rowSpacing: Theme.spacingXs
            mirrored: bar.mirrored
            width: content.groupWidth(implicitWidth, false)
            // An empty group keeps some height, so a button can be dragged back into it.
            height: implicitHeight > 0 ? implicitHeight : Theme.previewTransportButtonSize
            x: content.groupX("start", width)
            y: content.groupY("start", height)
            Component.onCompleted: transportReorder.registerGroup("start", startRow)
            Repeater {
                model: transportReorder.layout["start"]
                delegate: BarSlot {
                    reorder: transportReorder
                    group: "start"
                    items: bar.barItems
                    anchors.verticalCenter: undefined
                }
            }
        }

        BarWrapRow {
            id: transportRow
            spacing: Theme.spacingXs
            rowSpacing: Theme.spacingXs
            mirrored: bar.mirrored
            width: content.groupWidth(implicitWidth, true)
            // An empty group keeps some height, so a button can be dragged back into it.
            height: implicitHeight > 0 ? implicitHeight : Theme.previewTransportButtonSize
            x: content.groupX("transport", width)
            y: content.groupY("transport", height)
            Component.onCompleted: transportReorder.registerGroup("transport", transportRow)
            Repeater {
                model: transportReorder.layout["transport"]
                delegate: BarSlot {
                    reorder: transportReorder
                    group: "transport"
                    items: bar.barItems
                    anchors.verticalCenter: undefined
                }
            }
        }

        BarWrapRow {
            id: endRow
            spacing: Theme.spacingXs
            rowSpacing: Theme.spacingXs
            mirrored: bar.mirrored
            width: content.groupWidth(implicitWidth, false)
            // An empty group keeps some height, so a button can be dragged back into it.
            height: implicitHeight > 0 ? implicitHeight : Theme.previewTransportButtonSize
            x: content.groupX("end", width)
            y: content.groupY("end", height)
            Component.onCompleted: transportReorder.registerGroup("end", endRow)
            Repeater {
                model: transportReorder.layout["end"]
                delegate: BarSlot {
                    reorder: transportReorder
                    group: "end"
                    items: bar.barItems
                    anchors.verticalCenter: undefined
                }
            }
        }
    }

    BarReorderLayer {
        id: reorderLayer
        reorder: transportReorder
    }
}
