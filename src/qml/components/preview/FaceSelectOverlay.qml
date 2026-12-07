pragma ComponentBehavior: Bound
import QtQuick
import Drift

// Dafin: the selected clip's tracked faces on the preview, so different people can get different
// face effects. Every face found at the playhead gets an outline in its own colour and a numbered
// tag listing the face effects that follow it. Clicking a tag picks that person: the next face
// effect added to the clip goes to them (FaceTrackingController::setActiveFace), and the Face
// tracking section in the Effects tab highlights the same face.
//
// Shown only when the clip's face track holds two or more people; with one there is nothing to
// choose. The desktop preview's transform companion, laid over the canvas rect.
//
// Like DepthEffectOverlay, everything hangs off `clipFrame`: faces are placed in 0..1 of the
// clip's own frame, so the outlines travel with the clip's transform. Only the tags take the
// pointer, so the clip can still be dragged by a face.
Item {
    id: root

    // EditorState.faces.facesAtPlayhead() for the selected clip.
    property var info: ({})
    // PreviewController::trackerFrameOf() for the media clip those faces belong to.
    property var frame: ({})

    readonly property bool shown: !!info.hasFrame && (info.faceCount || 0) > 1 && !!frame.hasFrame
                                  && !EditorState.playing
    readonly property int active: info.active || 0

    readonly property real canvasW: Math.max(1, frame.canvasWidth || 1)
    readonly property real canvasH: Math.max(1, frame.canvasHeight || 1)
    readonly property real sx: root.width / canvasW
    readonly property real sy: root.height / canvasH

    function refreshOverlay() {
        // Hidden: onVisibleChanged catches up when shown. While playing the boxes would trail
        // the faces, so they wait for the stop.
        if (!visible || EditorState.playing)
            return
        const track = EditorState.selectedTrack
        const clip = EditorState.selectedClip
        const next = track >= 0 && clip >= 0 ? EditorState.faces.facesAtPlayhead(track, clip)
                                             : ({ hasFrame: false })
        frame = next.hasFrame ? EditorState.preview.trackerFrameOf(next.track, next.clip) : ({})
        info = next
        // Set imperatively, as DepthEffectOverlay does: binding the model re-enters when
        // tracksChanged fires during delegate setup.
        faceRepeater.model = next.hasFrame ? (next.faces || []) : []
    }

    // The enabled face effects following `slot`, by name, in stack order.
    function labelsFor(slot) {
        const out = []
        for (const effect of root.info.effects || []) {
            if (effect.enabled && effect.face === slot)
                out.push(effect.label)
        }
        return out
    }

    function pick(slot) {
        EditorState.faces.setActiveFace(EditorState.selectedTrack, EditorState.selectedClip, slot)
    }

    onVisibleChanged: if (visible) refreshOverlay()
    Component.onCompleted: refreshOverlay()

    Connections {
        target: EditorState
        function onTracksChanged() { root.refreshOverlay() }
        // The clip being moved, scaled or turned under the faces, or a Face chip in the inspector.
        function onClipPropertiesPreviewed(trackIndex, clipIndex, keys) {
            for (const k of keys) {
                if (k.startsWith("fx.") || k === "x" || k === "y" || k === "width"
                        || k === "height" || k === "rotation" || k === "rotationX"
                        || k === "rotationY" || k === "z" || k === "perspective") {
                    root.refreshOverlay()
                    return
                }
            }
        }
        function onSelectionChanged() { root.refreshOverlay() }
        function onSelectedClipDataChanged() { root.refreshOverlay() }
        // A scrub moves the playhead per scroll event; catch up once when it ends.
        function onPlayheadSecondsChanged() {
            if (!EditorState.scrubbing)
                root.refreshOverlay()
        }
        function onScrubbingChanged() {
            if (!EditorState.scrubbing)
                root.refreshOverlay()
        }
        function onPlayingChanged() {
            if (!EditorState.playing)
                root.refreshOverlay()
        }
    }

    Connections {
        target: EditorState.faces
        function onActiveFaceChanged() { root.refreshOverlay() }
    }

    Item {
        id: clipFrame
        visible: root.shown
        x: (root.frame.x || 0) * root.sx
        y: (root.frame.y || 0) * root.sy
        width: Math.max(1, (root.frame.width || root.canvasW) * root.sx)
        height: Math.max(1, (root.frame.height || root.canvasH) * root.sy)
        transformOrigin: Item.Center
        // A tilted clip, or one moved by a transform layer, goes through the clip's pose instead
        // of the flat spin, as MotionPickOverlay places it.
        readonly property bool is3d: (root.frame.rotationX || 0) !== 0 || (root.frame.rotationY || 0) !== 0
                                     || (root.frame.z || 0) !== 0
                                     || root.frame.anchorX !== undefined || root.frame.anchorY !== undefined
        readonly property bool hasParent: root.frame.parentActive === true
        rotation: is3d || hasParent ? 0 : (root.frame.rotation || 0)
        transform: Matrix4x4 {
            matrix: clipFrame.is3d || clipFrame.hasParent
                    ? EditorState.preview.clipPoseMatrix(root.frame, root.frame.x || 0, root.frame.y || 0,
                                                        root.frame.width || root.canvasW,
                                                        root.frame.height || root.canvasH,
                                                        root.frame.rotation || 0, root.sx, root.sy)
                    : Qt.matrix4x4()
        }

        Repeater {
            id: faceRepeater

            delegate: Item {
                id: face
                required property var modelData
                readonly property int slot: modelData.index
                readonly property color tint: Theme.categoryColor(slot)
                readonly property bool isActive: slot === root.active
                readonly property var labels: root.labelsFor(slot)
                // The oval's bounding box with a little room, so the outline sits around the
                // hair line and chin rather than on them. Lengths are in frame widths.
                readonly property real boxW: Math.max(24, modelData.rx * 2.3 * clipFrame.width)
                readonly property real boxH: Math.max(24, modelData.ry * 2.3 * clipFrame.width)
                readonly property bool lit: isActive || outlineHover.hovered || tagArea.containsMouse

                x: modelData.x * clipFrame.width
                y: modelData.y * clipFrame.height

                Rectangle {
                    id: outline
                    x: -face.boxW / 2
                    y: -face.boxH / 2
                    width: face.boxW
                    height: face.boxH
                    rotation: face.modelData.angle || 0
                    radius: Math.min(width, height) * 0.2
                    color: "transparent"
                    border.width: Theme.c.faceSelectOverlay.borderWidth * (face.isActive ? 3 : (face.lit ? 2 : 1.5))
                    border.color: face.tint
                    opacity: face.lit ? 1 : 0.7

                    // Hover only: a HoverHandler does not take the press, so dragging the clip by
                    // the face still reaches the transform gizmo below.
                    HoverHandler {
                        id: outlineHover
                    }
                }

                // The tag sits above the face, kept inside the clip's frame so a face near the
                // top edge still has one to click.
                Rectangle {
                    id: tag
                    readonly property real above: -face.boxH / 2 - height - Theme.spacingXs
                    x: -width / 2
                    y: Math.max(-face.y, above)
                    height: Theme.c.faceSelectOverlay.tagHeight
                    width: Math.min(240, tagRow.implicitWidth + Theme.spacingMd * 2)
                    radius: height / 2
                    color: face.isActive ? face.tint : Theme.c.faceSelectOverlay.tagBackground
                    border.width: Theme.c.faceSelectOverlay.borderWidth * 1.5
                    border.color: face.tint
                    opacity: face.lit ? 1 : 0.92

                    Row {
                        id: tagRow
                        anchors.verticalCenter: parent.verticalCenter
                        x: Theme.spacingMd
                        spacing: Theme.spacingXs

                        Text {
                            text: String(face.slot + 1)
                            color: face.isActive ? Theme.c.faceSelectOverlay.tagForegroundActive
                                                 : Theme.c.faceSelectOverlay.tagForeground
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeXs
                            font.weight: Font.DemiBold
                        }

                        Text {
                            width: Math.min(implicitWidth, 240 - Theme.spacingMd * 2 - 16)
                            visible: text !== ""
                            text: face.labels.length > 0 ? "· " + face.labels.join(", ") : ""
                            elide: Text.ElideRight
                            color: face.isActive ? Theme.c.faceSelectOverlay.tagForegroundActive
                                                 : Theme.c.faceSelectOverlay.tagForeground
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeXs
                        }
                    }

                    MouseArea {
                        id: tagArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        acceptedButtons: Qt.LeftButton
                        preventStealing: true
                        onWheel: (wheel) => { wheel.accepted = false }
                        onClicked: root.pick(face.slot)
                    }

                    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
                    // panel and most never show. visible is bound after creation so the reveal delay still applies.
                    Loader {
                        id: tipLoader
                        visible: false
                        readonly property bool want: tagArea.containsMouse
                        property bool made: false
                        onWantChanged: if (want) made = true
                        active: made || want
                        sourceComponent: Component {
                            ThemedToolTip {
                                parent: tipLoader.parent
                                text: face.isActive
                                      ? qsTr("Face %1 is picked: face effects you add now follow this person")
                                        .arg(face.slot + 1)
                                      : qsTr("Pick face %1: face effects you add next follow this person")
                                        .arg(face.slot + 1)
                                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
                            }
                        }
                    }
                }
            }
        }
    }
}
