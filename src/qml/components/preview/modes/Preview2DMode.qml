import QtQuick
import Drift
// Navigating the camera output: wheel zoom about the cursor with Ctrl, middle-drag pan, and the
// composition guides on the canvas. Takes only the middle button, so left-drags still reach the
// clip handles; in crop mode CropOverlay has the same gestures and takes them first.
// Dafin: with 360° content at the playhead (EditorState.preview.view360, docs/pilot-keyframe-camera.md
// "Looking around"), middle-drag looks around while the preview is at fit (zoomed in, it still
// pans), the wheel or Alt + wheel zooms the view as a 360° player does, and while the picture plays
// (the clip handles are away) a left-drag looks too.
Item {
    id: mode

    // The PreviewViewport this view navigates.
    property var viewport

    readonly property bool lookAround: EditorState.preview.view360.available === true
                                       && EditorState.preview.view360.canLook !== false
    readonly property real lookHeight: viewport && viewport.canvas ? Math.max(1, viewport.canvas.height) : Math.max(1, height)

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.MiddleButton
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.ArrowCursor

        property real lastX: 0
        property real lastY: 0
        // Dafin: this drag looks around a 360° picture instead of panning.
        property bool looking: false

        onPressed: (mouse) => {
            lastX = mouse.x
            lastY = mouse.y
            looking = mode.lookAround && !(mode.viewport && mode.viewport.viewMoved)
            if (looking)
                EditorState.preview.view360Learn("middle")
        }
        onPositionChanged: (mouse) => {
            if (!pressed)
                return
            if (looking)
                EditorState.preview.view360Drag(mouse.x - lastX, mouse.y - lastY, mode.lookHeight)
            else {
                mode.viewport.panX += mouse.x - lastX
                mode.viewport.panY += mouse.y - lastY
            }
            lastX = mouse.x
            lastY = mouse.y
        }
        onReleased: {
            if (looking)
                EditorState.preview.view360GestureEnd()
            looking = false
        }
        onCanceled: {
            if (looking)
                EditorState.preview.view360GestureEnd()
            looking = false
        }

        // Ctrl-less scrolls are explicitly rejected so they keep propagating: a MouseArea accepts
        // wheel events even with no onWheel bound.
        onWheel: (wheel) => {
            // Dafin: the wheel, or Alt + wheel, zooms a 360° view (the controller writes a flat
            // project's camera once the wheel settles). With Alt held some platforms turn the
            // wheel sideways, so either axis counts.
            const lookDelta = wheel.angleDelta.y !== 0 ? wheel.angleDelta.y : wheel.angleDelta.x
            if (mode.lookAround && lookDelta !== 0
                    && (wheel.modifiers === Qt.NoModifier || wheel.modifiers === Qt.AltModifier)) {
                EditorState.preview.view360Zoom(lookDelta / 120)
                EditorState.preview.view360Learn("zoom")
                wheel.accepted = true
                return
            }
            if (!(wheel.modifiers & Qt.ControlModifier) || wheel.angleDelta.y === 0) {
                wheel.accepted = false
                return
            }
            mode.viewport.zoomAt(wheel.x, wheel.y, wheel.angleDelta.y > 0 ? 1.15 : 1 / 1.15)
            wheel.accepted = true
        }
    }

    // Dafin: while playing, the transform handles are away; a left-drag on a 360° picture looks.
    DragHandler {
        id: playLook
        target: null
        acceptedButtons: Qt.LeftButton
        enabled: mode.lookAround && !EditorState.preview.handlesVisible && EditorState.preview.activeTool === "transform"
        property point last: Qt.point(0, 0)
        onActiveChanged: {
            if (active) {
                last = centroid.scenePressPosition
                EditorState.preview.view360Learn((centroid.modifiers & Qt.AltModifier) ? "altdrag" : "drag")
            } else {
                EditorState.preview.view360GestureEnd()
            }
        }
        onCentroidChanged: {
            if (!active)
                return
            const q = centroid.scenePosition
            EditorState.preview.view360Drag(q.x - last.x, q.y - last.y, mode.lookHeight)
            last = q
        }
    }

    // Two-finger zoom and pan, the touch counterpart of the wheel and middle-drag above.
    PinchHandler {
        id: viewPinch
        target: null
        acceptedDevices: PointerDevice.TouchScreen

        property real lastScale: 1
        property point lastCentroid

        // Both signals fire for the same event; consuming the deltas makes the second call a no-op.
        function step() {
            if (!active)
                return
            const c = centroid.position
            if (activeScale !== lastScale && lastScale > 0) {
                mode.viewport.zoomAt(c.x, c.y, activeScale / lastScale)
                lastScale = activeScale
            }
            mode.viewport.panX += c.x - lastCentroid.x
            mode.viewport.panY += c.y - lastCentroid.y
            lastCentroid = c
        }

        onActiveChanged: {
            if (!active)
                return
            lastScale = activeScale
            lastCentroid = centroid.position
        }
        onActiveScaleChanged: step()
        onCentroidChanged: step()
    }

    // Drawn on the canvas itself, so it is clipped to the frame and sits under the status text.
    GuideLayer {
        parent: mode.viewport ? mode.viewport.canvas : mode
        anchors.fill: parent
    }
}
