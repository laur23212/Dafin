import QtQuick
import Drift

// Fade dot at a clip corner. `outgoing` is fade-out; otherwise fade-in.
//
// Dafin: the dot only reacts to a deliberate grab. Its hit area is the dot (plus a hair of
// slack), not a 25 px patch around the corner, and a press that never moves changes nothing, so
// a click aimed at the clip's edge or body can no longer set a fade by accident.
Rectangle {
    id: handle

    required property var owner
    property bool outgoing: false

    readonly property bool areaContainsMouse: fadeMouse.containsMouse
    readonly property bool areaPressed: fadeMouse.pressed

    width: owner.fadeHandleSize
    height: owner.fadeHandleSize
    radius: owner.fadeHandleSize / 2
    y: 2
    z: 40
    // Dafin: the dot only shows once the clip is wide enough on screen (zoomed in), so a zoomed-out
    // clip's top corners stay free for grabbing and dragging its edges. A dot being dragged stays.
    visible: owner.timelineFadeHandles && owner.selected
             && (owner.width >= owner.fadeHandleMinWidth || fadeMouse.pressed)
    color: Theme.c.timelineFadeHandle.background
    border.color: Theme.c.timelineFadeHandle.border
    border.width: Theme.c.timelineFadeHandle.borderWidth

    // Grows a little under the pointer, so it is clear when a press would take the dot.
    scale: (fadeMouse.containsMouse || fadeMouse.pressed) ? 1.25 : 1.0
    Behavior on scale {
        NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }

    Binding {
        target: handle
        property: "x"
        when: !fadeMouse.pressed
        value: {
            const inset = owner.fadeHandleInset
            const maxX = owner.width - inset - handle.width
            const seconds = outgoing ? (owner.clipData.fadeOut || 0) : (owner.clipData.fadeIn || 0)
            const raw = outgoing
                    ? owner.width - seconds * owner.panel.pxPerSecond - handle.width / 2
                    : seconds * owner.panel.pxPerSecond - handle.width / 2
            return Math.max(inset, Math.min(maxX, raw))
        }
    }

    MouseArea {
        id: fadeMouse
        anchors.fill: parent
        // Two pixels of slack for the pointer, no more. This used to reach 6 px past the dot on
        // three sides, which covered the top of the trim strip and turned most presses there into
        // a fade.
        anchors.leftMargin: -2
        anchors.rightMargin: -2
        anchors.topMargin: -2
        anchors.bottomMargin: owner.height < 35 ? 0 : -2
        z: 1
        preventStealing: true
        hoverEnabled: true
        cursorShape: Qt.SizeHorCursor

        // The drag only opens (and the undo step only starts) once the pointer has really moved,
        // so a plain click on the dot is a no-op.
        property bool dragging: false
        property real pressSceneX: 0
        // The fade's own position minus the pointer, in clip pixels, taken at press, so the fade
        // follows how far the pointer moves instead of jumping to wherever it is.
        property real grabOffset: 0
        readonly property real dragSlop: Math.min(4, Qt.styleHints.startDragDistance)

        function pointerX(mouse) {
            return mapToItem(owner, mouse.x, mouse.y).x
        }

        function endDrag(commit) {
            if (!dragging)
                return
            dragging = false
            if (commit)
                EditorState.commitPreviewDrag()
            else
                EditorState.cancelPreviewDrag()
        }

        onPressed: (mouse) => {
            Qt.callLater(function() { owner.forceActiveFocus() })
            mouse.accepted = true
            dragging = false
            pressSceneX = mapToItem(null, mouse.x, mouse.y).x
            const seconds = handle.outgoing ? (owner.clipData.fadeOut || 0)
                                            : (owner.clipData.fadeIn || 0)
            const fadePx = seconds * owner.panel.pxPerSecond
            grabOffset = (handle.outgoing ? owner.width - fadePx : fadePx) - pointerX(mouse)
        }
        onPositionChanged: (mouse) => {
            if (!pressed)
                return
            if (!dragging) {
                if (Math.abs(mapToItem(null, mouse.x, mouse.y).x - pressSceneX) < dragSlop)
                    return
                dragging = true
                EditorState.beginPreviewDrag(qsTr("Adjust fade"))
            }
            const px = Math.max(0, Math.min(owner.width, pointerX(mouse) + grabOffset))
            handle.x = Math.max(owner.fadeHandleInset,
                                Math.min(owner.width - owner.fadeHandleInset - handle.width,
                                         px - handle.width / 2))
            if (handle.outgoing) {
                EditorState.previewSetClipFade(owner.trackIndex, owner.clipIndex,
                                               owner.clipData.fadeIn || 0,
                                               Math.max(0, (owner.width - px) / owner.panel.pxPerSecond))
            } else {
                EditorState.previewSetClipFade(owner.trackIndex, owner.clipIndex,
                                               px / owner.panel.pxPerSecond,
                                               owner.clipData.fadeOut || 0)
            }
        }
        onReleased: endDrag(true)
        onCanceled: endDrag(false)

        HoverHandler { cursorShape: Qt.SizeHorCursor }

        Loader {
            anchors.fill: parent
            active: owner.tooltipsActive
            sourceComponent: Component {
                ThemedToolTip {
                    visible: fadeMouse.pressed || fadeMouse.containsMouse
                    text: handle.outgoing
                          ? qsTr("Fade out %1s").arg((owner.clipData.fadeOut || 0).toFixed(2))
                          : qsTr("Fade in %1s").arg((owner.clipData.fadeIn || 0).toFixed(2))
                }
            }
        }
    }
}
