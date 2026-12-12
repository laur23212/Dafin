import QtQuick
import Drift

// Dafin: a brush mask playing its strokes back. Still, the mask is the finished painting throughout;
// animated, the brush paints it in over the time set here, stroke after stroke in the order they
// were painted — so with the Eraser over a clip it wipes the clip away to show the one below, as if
// the brush were painting that one in. The ready-made strokes paint the whole clip in one go
// (a sweep, a zigzag or a spiral), with the brush in hand and in the direction picked.
//
// The host says which clip, and whether the mask is the clip's own (the Video tab's Draw Mask,
// `onHost`) or the one selected in the Masking panel.
Column {
    id: section

    property int trackIndex: -1
    property int clipIndex: -1
    property bool onHost: false

    // brushAnimation(): {has, recorded, animate, duration, delay, reverse}, seconds.
    property var info: ({})
    readonly property bool hasMask: !!info.has
    readonly property bool recorded: !!info.recorded
    readonly property bool animated: !!info.animate
    readonly property bool valid: trackIndex >= 0 && clipIndex >= 0

    property string pattern: "zigzag"
    property string direction: "down"
    // A spiral only turns one way or the other.
    onPatternChanged: if (pattern === "spiral" && (direction === "down" || direction === "up")) direction = "right"

    spacing: Theme.spacingSm

    function refresh() {
        section.info = section.valid
                        ? EditorState.masking.brushAnimation(section.trackIndex, section.clipIndex, section.onHost)
                        : ({})
    }
    function set(key, value) {
        if (section.valid)
            EditorState.masking.setBrushAnimation(section.trackIndex, section.clipIndex, section.onHost, key, value)
    }

    onTrackIndexChanged: refresh()
    onClipIndexChanged: refresh()
    onOnHostChanged: refresh()
    Component.onCompleted: refresh()

    Connections {
        target: EditorState.masking
        function onBrushAnimationChanged() { section.refresh() }
        // A stroke landed: the mask may only now exist, or have its first recorded strokes.
        function onBrushApplied(clipId) { section.refresh() }
    }
    Connections {
        target: EditorState
        // Undo, redo and every other edit of the clip come through here.
        function onSelectedClipDataChanged() { section.refresh() }
    }

    Text {
        width: parent.width
        text: qsTr("Stroke animation")
        color: Theme.c.transformInspector.foreground
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
        font.weight: Font.DemiBold
    }

    Row {
        spacing: Theme.spacingXs
        ThemedToggleButton {
            text: qsTr("Still")
            tooltip: qsTr("The mask is the finished painting from the start")
            enabled: section.hasMask
            checked: !section.animated
            onClicked: section.set("animate", false)
        }
        ThemedToggleButton {
            text: qsTr("Animate")
            tooltip: qsTr("The brush paints the mask in over time, stroke by stroke, in the order the strokes were painted")
            enabled: section.hasMask && section.recorded
            checked: section.animated
            onClicked: section.set("animate", true)
        }
    }

    Text {
        width: parent.width
        wrapMode: Text.WordWrap
        visible: !section.hasMask || !section.recorded
        text: !section.hasMask
              ? qsTr("Paint the mask, or use a ready-made stroke below, then animate it. With the Eraser on a clip above another, the brush wipes it away to show the clip below.")
              : qsTr("This mask has no strokes to play: it was painted before strokes were recorded, or just filled or cleared. Paint on it to animate from here.")
        color: Theme.c.transformInspector.foregroundMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }

    Column {
        width: parent.width
        spacing: Theme.spacingSm
        visible: section.animated

        AnimationRow {
            label: qsTr("Duration")
            tooltip: qsTr("How long the brush takes to paint every stroke")
            from: 0.2
            to: 20
            current: section.info.duration !== undefined ? section.info.duration : 2
            onCommitted: (v) => section.set("duration", v)
        }
        AnimationRow {
            label: qsTr("Start after")
            tooltip: qsTr("How long after the mask begins the brush starts")
            from: 0
            to: 10
            current: section.info.delay !== undefined ? section.info.delay : 0
            onCommitted: (v) => section.set("delay", v)
        }
        ThemedCheckBox {
            text: qsTr("Reverse: last stroke first, each from its end")
            checked: !!section.info.reverse
            onToggled: section.set("reverse", checked)
        }
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("While the brush is in hand the preview shows the finished painting. Press Play to watch it.")
            color: Theme.c.transformInspector.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
    }

    // ---- ready-made strokes ----
    Text {
        width: parent.width
        text: qsTr("Ready-made stroke")
        color: Theme.c.transformInspector.foregroundMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }

    Flow {
        width: parent.width
        spacing: Theme.spacingXs
        Repeater {
            model: [
                { id: "sweep", label: qsTr("Sweep"), hint: qsTr("One pass across the clip") },
                { id: "zigzag", label: qsTr("Zigzag"), hint: qsTr("Back and forth until the whole clip is covered") },
                { id: "spiral", label: qsTr("Spiral"), hint: qsTr("From the centre out until the corners are covered") }
            ]
            delegate: ThemedToggleButton {
                required property var modelData
                text: modelData.label
                tooltip: modelData.hint
                checked: section.pattern === modelData.id
                onClicked: section.pattern = modelData.id
            }
        }
    }

    Flow {
        width: parent.width
        spacing: Theme.spacingXs
        Repeater {
            model: section.pattern === "spiral"
                   ? [
                         { id: "right", label: qsTr("Clockwise"), hint: qsTr("The spiral turns clockwise") },
                         { id: "left", label: qsTr("Anticlockwise"), hint: qsTr("The spiral turns anticlockwise") }
                     ]
                   : [
                         { id: "right", label: "→", hint: qsTr("Left to right") },
                         { id: "left", label: "←", hint: qsTr("Right to left") },
                         { id: "down", label: "↓", hint: qsTr("Top to bottom") },
                         { id: "up", label: "↑", hint: qsTr("Bottom to top") }
                     ]
            delegate: ThemedToggleButton {
                required property var modelData
                text: modelData.label
                tooltip: modelData.hint
                checked: section.direction === modelData.id
                onClicked: section.direction = modelData.id
            }
        }
    }

    ThemedButton {
        text: EditorState.masking.brushErase ? qsTr("Erase it") : qsTr("Paint it")
        variant: "secondary"
        enabled: section.valid
        tooltip: EditorState.masking.brushErase
                 ? qsTr("Erase the clip along this stroke with the brush in hand: animated, it wipes the clip away to show what is below")
                 : qsTr("Paint the clip in along this stroke with the brush in hand")
        onClicked: EditorState.masking.brushPattern(section.trackIndex, section.clipIndex, section.onHost,
                                                    section.pattern, section.direction)
    }

    // A labelled slider in seconds that commits when let go (one undo step a drag).
    component AnimationRow: Row {
        id: animationRow
        property string label: ""
        property string tooltip: ""
        property real from: 0
        property real to: 10
        property real current: 0
        signal committed(real value)

        width: parent ? parent.width : 0
        spacing: Theme.spacingSm

        Text {
            id: rowLabel
            width: 76
            anchors.verticalCenter: parent.verticalCenter
            text: animationRow.label
            color: Theme.c.transformInspector.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            elide: Text.ElideRight

            MouseArea {
                id: rowHover
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.NoButton
            }
            Loader {
                id: rowTip
                visible: false
                readonly property bool want: rowHover.containsMouse && animationRow.tooltip !== ""
                property bool made: false
                onWantChanged: if (want) made = true
                active: made || want
                sourceComponent: Component {
                    ThemedToolTip {
                        parent: rowTip.parent
                        text: animationRow.tooltip
                        Component.onCompleted: visible = Qt.binding(() => rowTip.want)
                    }
                }
            }
        }

        ThemedSlider {
            id: rowSlider
            width: Math.max(1, animationRow.width - 76 - animationRow.spacing)
            anchors.verticalCenter: parent.verticalCenter
            label: animationRow.label
            from: animationRow.from
            to: animationRow.to
            valueFormatter: function (v) { return Number(v).toFixed(1) + " s" }
            Binding on value {
                when: !rowSlider.pressed
                value: animationRow.current
            }
            // A drag commits once, when let go; the keyboard and the wheel commit as they go.
            onPressedChanged: if (!pressed) animationRow.committed(value)
            onMoved: if (!pressed) animationRow.committed(value)
        }
    }
}
