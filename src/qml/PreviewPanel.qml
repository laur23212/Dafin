import QtQuick
import QtQuick.Window
import Drift
// The desktop preview: the shared viewport and tools, the on-screen controls that fade over it,
// and the transport bar underneath.
PanelFrame {
    id: root

    // Dafin tutorial: guided-tour id and the "?" that opens this panel's page.
    TourTarget { tourId: "panel.preview"; target: root }
    TutorialHelpButton {
        featureId: "preview-panel"
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 3
    }

    // The crop overlay's gesture hint, dismissed once per session rather than per crop.
    property bool cropHintDismissed: false

    // Dafin: the gear menu's view aids, drawn over the picture, and the viewport its zoom acts on.
    property bool showSafeZones: false
    property bool showRuler: false
    readonly property var viewportItem: panelViewport
    function openVideoSizeDialog() { videoSizeLoader.ensure().openDialog() }

    LazyLoader {
        id: videoSizeLoader
        sourceComponent: Component { VideoSizeDialog { } }
    }

    Shortcut {
        sequence: "Ctrl+P"
        onActivated: root.showRuler = !root.showRuler
    }
    Shortcut {
        sequence: "Ctrl+;"
        onActivated: EditorState.preview.guidesEnabled = !EditorState.preview.guidesEnabled
    }

    HoverHandler {
        onHoveredChanged: ShellBridge.previewHovered = hovered
    }
    Component.onDestruction: ShellBridge.previewHovered = false

    readonly property real currentSeconds: EditorState.playheadSeconds
    readonly property real durationSeconds: EditorState.durationSeconds
    // Driven by Main, which owns the window and the panels that hide around it.
    property bool previewFullscreen: false
    signal fullscreenRequested()

    // Frame rate of the project, not a fixed 30 — the timecode readout showed
    // wrong frame numbers for every project that was not 30fps.
    readonly property int projectFps: {
        void EditorState.tracksRevision
        const fps = EditorState.projectFile.projectFps()
        return fps > 0 ? fps : 30
    }

    function formatTimecode(seconds) {
        const fps = root.projectFps;
        const totalFrames = Math.round(seconds * fps);
        const h = Math.floor(totalFrames / (fps * 3600));
        const m = Math.floor(totalFrames / (fps * 60)) % 60;
        const s = Math.floor(totalFrames / fps) % 60;
        const f = totalFrames % fps;
        function pad(n) { return n.toString().padStart(2, "0"); }
        return pad(h) + ":" + pad(m) + ":" + pad(s) + ":" + pad(f);
    }

    // Fullscreen gives the whole screen to the picture: no gutter, and the transport joins the OSD
    // over it instead of taking a strip of its own.
    color: previewFullscreen ? Theme.c.previewPanel.backgroundFullscreen : Theme.c.previewPanel.background
    border.width: previewFullscreen ? Theme.c.previewPanel.borderWidthFullscreen : Theme.c.previewPanel.borderWidth
    radius: previewFullscreen ? Theme.c.previewPanel.radiusFullscreen : Theme.c.previewPanel.radius

    // Dafin: Filmora's Video Scopes. The button in the bar above the picture shows them in a strip
    // under the picture; the strip's own button opens them in a window instead.
    property bool scopesShown: false
    property bool scopesFloating: false
    VideoScopesState { id: scopesState }

    Window {
        id: scopesWindow
        visible: root.scopesShown && root.scopesFloating
        transientParent: root.Window.window
        title: qsTr("Video Scopes")
        flags: Qt.Tool | Qt.WindowTitleHint | Qt.WindowCloseButtonHint | Qt.WindowMinMaxButtonsHint
        width: 560
        height: 420
        minimumWidth: 320
        minimumHeight: 220
        color: Theme.c.panelFrame.background
        // Closing puts the scopes back under the picture; the binding on `visible` must survive.
        onClosing: function(close) {
            close.accepted = false
            root.scopesFloating = false
        }

        VideoScopesView {
            anchors.fill: parent
            scopeState: scopesState
            floating: true
            active: scopesWindow.visible
        }
    }

    // Dafin: the quality dropdown above the picture, as in Filmora. Lower qualities render fewer
    // pixels to spare the processor and graphics card; the export is never affected.
    Item {
        id: qualityBar
        anchors.top: parent.top
        anchors.topMargin: root.border.width
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - root.border.width * 2
        height: root.previewFullscreen ? 0 : Theme.controlHeight + Theme.spacingMd * 2
        visible: !root.previewFullscreen

        // Dafin: Move & size and Pose for a selected 3D model, left of the quality menu.
        Model3dToolbar {
            anchors.left: parent.left
            anchors.leftMargin: Theme.spacingLg
            anchors.right: qualityCombo.left
            anchors.rightMargin: Theme.spacingMd
            anchors.verticalCenter: parent.verticalCenter
            height: implicitHeight
        }

        IconButton {
            id: scopesButton
            anchors.right: parent.right
            anchors.rightMargin: Theme.spacing2xl + Theme.spacingSm
            anchors.verticalCenter: parent.verticalCenter
            glyph: "activity"
            active: root.scopesShown
            tooltip: qsTr("Video Scopes")
            onClicked: root.scopesShown = !root.scopesShown
        }

        // Dafin: the 360° / 180° / VR menu, right beside Video Scopes. One pick sets the project's
        // output and wraps the selected video to match; VrEyeBar below then offers Merged / Both eyes.
        ProjectionMenuButton {
            id: projectionButton
            anchors.right: scopesButton.left
            anchors.rightMargin: Theme.spacingSm
            anchors.verticalCenter: parent.verticalCenter
        }

        // Dafin: the Pilot keyframe camera (docs/pilot-keyframe-camera.md), beside Video Scopes. On, the
        // preview becomes a 3D flight: fly the camera (or a title, a video) with W/A/S/D/E/Q and the
        // mouse, key it with K; off, the view stays where it was flown and the 2D tools return.
        IconButton {
            id: pilotButton
            objectName: "pilotCameraButton"
            anchors.right: projectionButton.left
            anchors.rightMargin: Theme.spacingSm
            anchors.verticalCenter: parent.verticalCenter
            glyph: "helicopter"
            active: EditorState.preview.pilot
            tooltip: EditorState.preview.pilot
                     ? qsTr("Pilot keyframe camera: on (Alt+P or Esc to finish; the view stays where you flew)")
                     : qsTr("Pilot keyframe camera (Alt+P): fly through the scene like a helicopter and key the camera, "
                            + "titles and clips as you go. Also looks around 360° video.")
            onClicked: EditorState.preview.pilot = !EditorState.preview.pilot
        }

        ThemedComboBox {
            id: qualityCombo
            anchors.right: pilotButton.left
            anchors.rightMargin: Theme.spacingMd
            anchors.verticalCenter: parent.verticalCenter
            implicitHeight: Theme.controlHeightSm
            leftPadding: Theme.spacingMd
            rightPadding: Theme.spacing2xl
            font.pixelSize: Theme.fontSizeXs
            readonly property var values: ["full", "half", "quarter", "eighth", "auto"]
            model: [qsTr("Full Quality"), qsTr("1/2 Quality"), qsTr("1/4 Quality"),
                    qsTr("1/8 Quality (Eco)"), qsTr("Auto Quality")]
            width: Math.max(implicitWidth, widestContentWidth + leftPadding + rightPadding)
            tooltip: qsTr("Preview quality. Lower is smoother and spares the processor and graphics "
                          + "card while editing; the export is never affected.")
            currentIndex: Math.max(0, values.indexOf(EditorState.playback.previewQuality))
            onActivated: EditorState.playback.previewQuality = values[currentIndex]
        }
        // Dafin: in the Motion Graphics workspace, what the preview draws at a glance ("Half · blur off").
        // Scrubbing and playback are always fast and without motion blur; a click switches the paused
        // preview's blur on or off. The export always uses the full quality and the scene's blur.
        ThemedChip {
            objectName: "mgPreviewQualityPill"
            visible: !!EditorState.motionGraphics && EditorState.motionGraphics.open
            anchors.right: qualityCombo.left
            anchors.rightMargin: Theme.spacingSm
            anchors.verticalCenter: parent.verticalCenter
            variant: "outline"
            text: ["Full", "Half", "Quarter", "1/8", "Auto"][qualityCombo.currentIndex] + " · "
                  + (EditorState.motionGraphics && EditorState.motionGraphics.previewBlur ? qsTr("blur on") : qsTr("blur off"))
            tooltip: qsTr("The preview while paused. Scrubbing and playing are always quick and without blur; the export always has the full quality and blur. Click to show the blur while paused.")
            onClicked: EditorState.motionGraphics.previewBlur = !EditorState.motionGraphics.previewBlur
        }
    }

    // Dafin: Merged / Both eyes, above the picture, only while a VR picture is on screen. Takes no
    // room otherwise and in fullscreen.
    VrEyeBar {
        id: eyeBar
        anchors.top: qualityBar.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - root.border.width * 2
        allowed: !root.previewFullscreen
    }

    Item {
        id: viewportOuter
        anchors.top: eyeBar.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - root.border.width * 2
        // The transport bar grows as it wraps; a short, narrow panel can leave no room for the picture.
        height: Math.max(0, (root.previewFullscreen
                             ? parent.height
                             : parent.height - bottomBar.height - qualityBar.height - eyeBar.height
                               - scopesHost.height)
                            - root.border.width * 2)
        clip: true

        // Dafin: camera flash over the picture when a screenshot is taken (the camera button under it).
        Rectangle {
            id: screenshotFlash
            anchors.fill: parent
            z: 1000
            color: "white"
            opacity: 0
            visible: opacity > 0
            enabled: false
            NumberAnimation on opacity {
                id: flashAnim
                running: false
                from: 0.75; to: 0; duration: 380
                easing.type: Easing.OutQuad
            }
            Connections {
                target: EditorState
                function onPreviewScreenshotStarted() {
                    flashAnim.restart()
                }
            }
        }

        PreviewViewport {
            id: panelViewport
            anchors.fill: parent
            // The inset is also the gutter the transform grips overflow into when a clip sits
            // flush against a canvas edge — viewportOuter clips, so a zero margin would shear
            // the bottom handles in half. Fullscreen is for watching, so the frame fills it.
            anchors.margins: root.previewFullscreen ? 0 : Theme.spacingLg

            toolHost.tools: ({
                transform: transformTool,
                mask: maskTool,
                crop: cropTool,
                guideEdit: guideEditTool,
                maskDraw: maskDrawTool,
                maskPen: maskPenTool,
                maskBrush: maskBrushTool,
                maskAi: maskAiTool,
                tracker: trackerTool,
                sceneReframe: sceneReframeTool,
                sceneCamera: sceneCameraTool,
                sceneMask: sceneMaskTool,
                pilot: pilotTool
            })
            toolHost.companion: transformCompanion

            // Dafin view aids, parented to the canvas so they follow zoom and pan with the picture.
            Loader {
                active: root.showSafeZones
                parent: panelViewport.canvas
                anchors.fill: parent
                z: 5
                sourceComponent: PreviewSafeZonesOverlay { }
            }
            Loader {
                active: root.showRuler
                parent: panelViewport.canvas
                anchors.fill: parent
                z: 6
                sourceComponent: PreviewRulerOverlay { }
            }

            // Under the canvas, as navigation always was: it only takes the buttons and wheel
            // events the tools leave alone.
            Preview2DMode {
                anchors.fill: parent
                z: -1
                viewport: panelViewport
            }

            // Dafin motion tracking: above every tool while it waits for the click on the point,
            // and otherwise only a progress badge that takes no input.
            MotionPickOverlay {
                anchors.fill: parent
                z: 200
                canvas: panelViewport.canvas
            }

            // Dafin AI Fill: the area and point marked for the open AI Fill card, drawn on the
            // picture and editable; while the card arms a mode, the next drag or click marks them.
            AiFillTargetOverlay {
                anchors.fill: parent
                z: 190
                canvas: panelViewport.canvas
            }
        }

        PreviewOsd {
            id: osd
            anchors.fill: parent
            z: 1
            viewport: panelViewport
            interacting: panelViewport.toolHost.interacting
            held: root.previewFullscreen && (bottomHover.hovered || scrubSlider.pressed)
        }

        // Dafin: the 360° navigator, in the picture's bottom-right corner whenever there is 360°
        // content at the playhead (docs/pilot-keyframe-camera.md, "Looking around"). Above the tools,
        // so its own presses never reach the clip handles; it takes none outside itself.
        View360Navigator {
            anchors.fill: parent
            z: 2
            canvas: panelViewport.canvas
            raised: EditorState.preview.pilot
        }
    }

    // Dafin: the Video Scopes strip, between the picture and the transport buttons.
    Item {
        id: scopesHost
        readonly property bool wanted: root.scopesShown && !root.scopesFloating && !root.previewFullscreen
        anchors.bottom: bottomBar.top
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - root.border.width * 2
        height: wanted ? Math.min(280, Math.max(160, root.height * 0.26)) : 0
        visible: height > 0
        clip: true
        z: 1

        VideoScopesView {
            anchors.fill: parent
            scopeState: scopesState
            active: scopesHost.wanted
            onPopOutRequested: root.scopesFloating = true
            onCloseRequested: root.scopesShown = false
        }
    }

    // Shown while the grade is bypassed, so the picture is not taken for the graded one.
    Rectangle {
        id: originalBadge
        anchors.top: viewportOuter.top
        anchors.left: viewportOuter.left
        anchors.margins: Theme.spacingMd
        z: 2
        visible: EditorState.color.bypass
        height: 22
        width: originalText.implicitWidth + Theme.spacingLg * 2
        radius: height / 2
        color: Theme.c.previewOriginalBadge.background
        border.width: Theme.c.previewOriginalBadge.borderWidth
        border.color: Theme.c.previewOriginalBadge.border

        Text {
            id: originalText
            anchors.centerIn: parent
            text: qsTr("Original")
            color: Theme.c.previewOriginalBadge.foreground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.Medium
        }
    }

    // In fullscreen the bar sits over the picture, so it needs a surface of its own.
    PreviewFullscreenTransportScrim {
        anchors.fill: bottomBar
        z: 1
        shown: root.previewFullscreen && bottomBar.visible
        plateOpacity: bottomBar.opacity
    }

    // In fullscreen this is part of the OSD: it fades with it, and holds it up while in use.
    Column {
        id: bottomBar
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.border.width
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - root.border.width * 2
        z: 1
        opacity: !root.previewFullscreen || osd.shown ? 1 : 0
        visible: opacity > 0

        Behavior on opacity {
            NumberAnimation {
                duration: osd.shown ? Theme.durationFast : Theme.durationSlow
                easing.type: Theme.easing
            }
        }

        HoverHandler { id: bottomHover }

        // Scrub bar. Only in fullscreen: the timeline panel is the seek surface
        // everywhere else, and it is hidden in this mode.
        Item {
            id: scrubBar
            width: parent.width
            visible: root.previewFullscreen
            height: visible ? Theme.controlHeight : 0

            ThemedSlider {
                id: scrubSlider
                label: qsTr("Seek")
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.spacing2xl + Theme.spacingSm
                anchors.rightMargin: Theme.spacing2xl + Theme.spacingSm

                from: 0
                // Never collapse to a zero-width range: an empty project would
                // otherwise make the handle jump erratically.
                to: Math.max(0.001, root.durationSeconds)
                valueFormatter: function (v) { return root.formatTimecode(v) }

                onMoved: EditorState.playheadSeconds = value

                // Dafin: a drag is a scrub, like the timeline's: the steps in between take the
                // approximate, proxy-reading path and the frame it rests on is exact.
                property bool scrubbing: false
                function finishScrub() {
                    if (!scrubbing)
                        return
                    scrubbing = false
                    EditorState.endScrub()
                }
                onPressedChanged: {
                    if (pressed) {
                        scrubbing = true
                        EditorState.beginScrub()
                    } else {
                        finishScrub()
                    }
                }
                // Leaving fullscreen mid-drag hides the bar without a release.
                onVisibleChanged: if (!visible) finishScrub()
                Component.onDestruction: finishScrub()

                // Dragging assigns `value` directly, which would clobber a plain
                // binding to the playhead. Reasserting it only while released lets
                // playback drive the handle without fighting the drag.
                Binding on value {
                    when: !scrubSlider.pressed
                    value: root.currentSeconds
                }
            }
        }

        PreviewTransportBar {
            id: transportBar
            width: parent.width
            height: implicitHeight
            projectFps: root.projectFps
            currentSeconds: root.currentSeconds
            durationSeconds: root.durationSeconds
            fullscreen: root.previewFullscreen
            panel: root
            formatTimecode: root.formatTimecode
            onFullscreenRequested: root.fullscreenRequested()
        }
    }

    Component {
        id: pilotTool
        PilotOverlay {
            canvas: panelViewport.canvas
        }
    }

    Component {
        id: transformTool
        TransformOverlay {
            canvas: panelViewport.canvas
            onTextEditRequested: (track, clip, scenePos, selectAll, selectWord) =>
                                     panelViewport.textEditor.start(track, clip, selectAll, scenePos, selectWord)
            onVectorTextEditRequested: (track, clip) => panelViewport.vectorTextEditor.start(track, clip)
            onSceneTextEditRequested: (track, clip, scenePos) =>
                                          panelViewport.sceneTextEditor.start(track, clip, scenePos)
        }
    }

    // Dafin: the Scene Title camera tools (SceneReframeOverlay): Reframe drags a subject, Camera has the handles.
    Component { id: sceneReframeTool; SceneReframeOverlay { } }
    Component { id: sceneCameraTool; SceneReframeOverlay { cameraMode: true } }
    // Dafin: the Scene Title mask tools (SceneMaskOverlay): draw a rectangle, ellipse or freehand shape; edit points and feather.
    Component { id: sceneMaskTool; SceneMaskOverlay { } }

    Component {
        id: maskTool
        MaskOverlay { }
    }

    Component {
        id: maskDrawTool
        MaskDrawOverlay { }
    }

    // Dafin: the Pen tool (curves with handles) for masks.
    Component {
        id: maskPenTool
        MaskPenOverlay { }
    }

    Component {
        id: maskBrushTool
        MaskBrushOverlay { }
    }

    Component {
        id: maskAiTool
        MaskAiOverlay { }
    }

    Component {
        id: trackerTool
        TrackerOverlay { }
    }

    // Built fresh each crop session, so the frame starts from the whole canvas every time.
    Component {
        id: cropTool
        CropOverlay {
            previewViewport: panelViewport
            previewCanvas: panelViewport.canvas
            hintDismissed: root.cropHintDismissed
            onHintDismissedChanged: root.cropHintDismissed = hintDismissed
        }
    }

    Component {
        id: guideEditTool
        GuideEditOverlay {
            previewCanvas: panelViewport.canvas
        }
    }

    Component {
        id: transformCompanion

        Item {
            // Light and focus handles for the depth effects. Above the transform gizmo, but only
            // the handles take the pointer, so the clip itself can still be dragged.
            DepthEffectOverlay {
                x: panelViewport.canvas.x
                y: panelViewport.canvas.y
                width: panelViewport.canvas.width
                height: panelViewport.canvas.height
                visible: EditorState.preview.handlesVisible
            }

            // Dafin: the selected clip's tracked faces, numbered, when it holds several people;
            // a face's tag picks who the next face effect follows. Only the tags take the pointer.
            FaceSelectOverlay {
                x: panelViewport.canvas.x
                y: panelViewport.canvas.y
                width: panelViewport.canvas.width
                height: panelViewport.canvas.height
                visible: EditorState.preview.handlesVisible
            }

            // Dafin: the selected 3D model's rig joints while the toolbar's Pose box is on. Only the
            // dots take the pointer.
            PoseJointsOverlay {
                x: panelViewport.canvas.x
                y: panelViewport.canvas.y
                width: panelViewport.canvas.width
                height: panelViewport.canvas.height
                viewport: 0
            }

            // Dafin: the cells of a split screen, outlined and numbered while it is selected or
            // while media is dragged, so it is clear where a drop goes. Draws only.
            SplitScreenPreviewOverlay {
                x: panelViewport.canvas.x
                y: panelViewport.canvas.y
                width: panelViewport.canvas.width
                height: panelViewport.canvas.height
            }

            // Assets dragged from the browsers land here as overlays at the playhead, or onto the
            // clip under the pointer. Above the transform handles so a drag passing over a
            // selected clip still reaches it.
            PreviewDropOverlay {
                id: previewDrop
                x: panelViewport.canvas.x
                y: panelViewport.canvas.y
                width: panelViewport.canvas.width
                height: panelViewport.canvas.height
                enabled: EditorState.projectFile.projectWidth() > 0

                DropArea {
                    anchors.fill: parent
                    enabled: previewDrop.enabled
                    keys: AssetDrag.allKeys().concat(["text/uri-list"])

                    function isFileDrag(drop) {
                        return drop.keys.indexOf("text/uri-list") !== -1
                    }

                    function hoverDrop(drop) {
                        if (isFileDrag(drop)) {
                            previewDrop.hoverUrls(drop.hasUrls ? drop.urls : null, drop.x, drop.y)
                            return
                        }
                        const kind = kindOf(drop)
                        previewDrop.hover(kind, payloadOf(drop, kind), drop.x, drop.y)
                    }

                    function kindOf(drop) {
                        return AssetDrag.kindFromKeys(drop.keys)
                    }
                    function payloadOf(drop, kind) {
                        if (kind === "media" && EditorState.draggingAssetIndex >= 0)
                            return EditorState.draggingAssetIndex
                        return AssetDrag.payloadFromDrop(drop, kind)
                    }

                    onEntered: (drop) => hoverDrop(drop)
                    onPositionChanged: (drop) => hoverDrop(drop)
                    onExited: previewDrop.clear()
                    onDropped: (drop) => {
                        drop.accept(Qt.CopyAction)
                        // Dafin: the event is read here; the work waits until the drag has
                        // closed (AssetDrag.afterDrop).
                        const x = drop.x
                        const y = drop.y
                        if (isFileDrag(drop)) {
                            const urls = AssetDrag.copyUrls(drop)
                            AssetDrag.afterDrop(() => previewDrop.dropUrls(urls, x, y))
                            return
                        }
                        const kind = kindOf(drop)
                        const payload = payloadOf(drop, kind)
                        const label = AssetDrag.labelFromDrop(drop, kind)
                        AssetDrag.afterDrop(() => previewDrop.drop(kind, payload, label, x, y))
                    }
                }
            }
        }
    }

    // Seeks render from the engine itself (PlaybackEngine::setPlayheadUs).
    Connections {
        target: EditorState
        function onPlayingChanged() {
            if (!EditorState.playing)
                EditorState.playback.refreshFrame()
        }
    }

    Component.onCompleted: EditorState.playback.refreshFrame()
}
