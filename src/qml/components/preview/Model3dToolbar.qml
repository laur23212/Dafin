import QtQuick
import QtQuick.Dialogs
import Drift

// Dafin: above the preview while a 3D model is selected, two boxes, as a decorating game puts its
// tools at hand.
//
// Move & size: the flat box (move and resize it like any clip), or the 3D gizmo right on the
// model to move, turn or scale it in 3D. With a 3D tool, dragging the model slides it across the
// floor (Shift lifts it), the wheel turns it while it is held, , and . turn it 45°, [ and ] size it,
// Page Up/Down raise and lower it and the arrows step it along the floor.
//
// Pose: dots on the model's rig joints to drag into a pose, keyed over time; Auto-rig for a model
// that came without a rig, and Adjust rig to move the joints it made; the model's animation, and
// Add animation to play one from another file (a Meshy download) on it.
Item {
    id: root

    readonly property var clipData: EditorState.selectedClipData
    readonly property bool shown: !!clipData && clipData.kind === "model3d" && !!clipData.model3d
                                  && !clipData.model3d.isSplat
    readonly property int track: EditorState.selectedTrack
    readonly property int clip: EditorState.selectedClip
    readonly property var rig: {
        void EditorState.selectedClipData
        void EditorState.playheadSeconds
        return shown ? EditorState.model3dRigState(track, clip) : ({})
    }
    readonly property bool hasRig: !!rig.ok && rig.rig !== ""
    readonly property string poseMode: EditorState.preview.poseMode
    readonly property bool objectTools: EditorState.preview.objectTools && poseMode === ""

    function useTool(tool) {
        EditorState.preview.poseMode = ""
        if (tool === "") {
            EditorState.preview.objectTools = false
            return
        }
        EditorState.preview.objectTools = true
        EditorState.preview.gizmoTool = tool
    }

    function nudge(action) {
        EditorState.beginPreviewDrag()
        EditorState.preview.nudgeSelected3d(action, false, 0)
        EditorState.commitPreviewDrag()
    }

    function autoRig(kind) {
        const result = EditorState.autoRigModel3d(track, clip, kind || "humanoid")
        if (result.ok)
            EditorState.preview.poseMode = "pose"
        else if (result.error)
            Toasts.error(result.error)
    }

    function addAnimation(url) {
        const result = EditorState.addModel3dAnimationFile(track, clip, url.toString())
        if (!result.ok && result.error)
            Toasts.error(result.error)
    }

    visible: shown
    implicitHeight: flick.contentHeight

    Flickable {
        id: flick
        anchors.fill: parent
        contentWidth: boxes.implicitWidth
        contentHeight: boxes.implicitHeight
        interactive: contentWidth > width
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Row {
            id: boxes
            spacing: Theme.spacingSm

            Model3dToolbarBox {
                title: qsTr("Move & size")
                active: root.poseMode === ""

                IconButton {
                    glyph: Theme.icons.mousePointer
                    buttonSize: Theme.controlHeightSm
                    tooltip: qsTr("Flat box: drag, resize and turn the model like any clip")
                    active: !EditorState.preview.objectTools && root.poseMode === ""
                    onClicked: root.useTool("")
                }
                Repeater {
                    model: [
                        { value: "move", glyph: Theme.icons.move3d,
                          label: qsTr("Move in 3D: drag the arrows, or drag the model across the floor (Shift: up and down)") },
                        { value: "rotate", glyph: Theme.icons.rotate3d,
                          label: qsTr("Turn and tilt: drag a ring (, and . turn it 45°, the wheel turns it while you hold it)") },
                        { value: "scale", glyph: Theme.icons.scale3d,
                          label: qsTr("Scale: drag a handle ([ and ] make it smaller and bigger)") }
                    ]
                    delegate: IconButton {
                        required property var modelData
                        glyph: modelData.glyph
                        buttonSize: Theme.controlHeightSm
                        tooltip: modelData.label
                        active: root.objectTools && EditorState.preview.gizmoTool === modelData.value
                        onClicked: root.useTool(modelData.value)
                    }
                }
                IconButton {
                    glyph: Theme.icons.refresh
                    buttonSize: Theme.controlHeightSm
                    tooltip: qsTr("Turn 45° (. turns it this way, , the other way; with Alt 15°)")
                    onClicked: root.nudge("turnRight")
                }
                IconButton {
                    glyph: Theme.icons.box
                    buttonSize: Theme.controlHeightSm
                    tooltip: qsTr("Open the 3D view: build the scene from every side and move the camera through it")
                    onClicked: EditorState.preview.requestViewport3d()
                }
            }

            Model3dToolbarBox {
                title: qsTr("Pose")
                active: root.poseMode !== ""

                ThemedChip {
                    text: qsTr("Pose")
                    chipHeight: Theme.controlHeightSm
                    enabled: root.hasRig
                    selected: root.poseMode === "pose"
                    tooltip: root.hasRig
                             ? qsTr("Drag the dots on the joints to pose the model. The wheel over a dot twists that joint.")
                             : qsTr("This model has no rig (no bones to pose). Auto-rig makes one.")
                    onClicked: EditorState.preview.poseMode = root.poseMode === "pose" ? "" : "pose"
                }
                ThemedButton {
                    id: autoRigButton
                    visible: !root.hasRig && !!root.rig.canAutoRig
                    text: qsTr("Auto-rig")
                    glyph: Theme.icons.wand
                    tooltip: qsTr("Give this model a rig, bones you can pose. Adjust it by hand after if a joint is off.")
                    onClicked: autoRigMenu.popup(autoRigButton, 0, autoRigButton.height)
                }

                // Posing
                ThemedChip {
                    visible: root.poseMode === "pose"
                    text: qsTr("Reach")
                    chipHeight: Theme.controlHeightSm
                    selected: EditorState.preview.poseReach
                    tooltip: qsTr("On: dragging a hand or foot bends the whole arm or leg. Off: only the joint above it turns.")
                    onClicked: EditorState.preview.poseReach = !EditorState.preview.poseReach
                }
                ThemedChip {
                    visible: root.poseMode === "pose"
                    text: qsTr("Fingers")
                    chipHeight: Theme.controlHeightSm
                    selected: EditorState.preview.poseShowFine
                    tooltip: qsTr("Show the finger and toe joints too")
                    onClicked: EditorState.preview.poseShowFine = !EditorState.preview.poseShowFine
                }
                IconButton {
                    visible: root.poseMode === "pose" && !!root.rig.keyed
                    glyph: Theme.icons.chevronLeft
                    buttonSize: Theme.controlHeightSm
                    tooltip: qsTr("Previous pose key")
                    onClicked: EditorState.stepModel3dPoseKey(root.track, root.clip, -1)
                }
                IconButton {
                    visible: root.poseMode === "pose"
                    glyph: Theme.icons.diamondPlus
                    buttonSize: Theme.controlHeightSm
                    active: !!root.rig.keyAtPlayhead
                    tooltip: qsTr("Key this pose here. Pose again at another time and Dafin moves the model "
                                  + "from one pose to the next when it plays.")
                    onClicked: EditorState.keyModel3dPose(root.track, root.clip)
                }
                IconButton {
                    visible: root.poseMode === "pose" && !!root.rig.keyAtPlayhead
                    glyph: Theme.icons.diamondMinus
                    buttonSize: Theme.controlHeightSm
                    tooltip: qsTr("Delete the pose key here")
                    onClicked: EditorState.removeModel3dPoseKey(root.track, root.clip)
                }
                IconButton {
                    visible: root.poseMode === "pose" && !!root.rig.keyed
                    glyph: Theme.icons.chevronRight
                    buttonSize: Theme.controlHeightSm
                    tooltip: qsTr("Next pose key")
                    onClicked: EditorState.stepModel3dPoseKey(root.track, root.clip, 1)
                }
                IconButton {
                    visible: root.poseMode === "pose" && !!root.rig.posed
                    glyph: Theme.icons.reset
                    buttonSize: Theme.controlHeightSm
                    tooltip: qsTr("Reset the pose here (back to the rest pose or the animation)")
                    onClicked: EditorState.resetModel3dPose(root.track, root.clip, false)
                }

                // Adjusting an auto-rig
                ThemedChip {
                    visible: root.rig.rig === "auto"
                    text: qsTr("Adjust rig")
                    chipHeight: Theme.controlHeightSm
                    selected: root.poseMode === "rig"
                    tooltip: qsTr("Move the joints Auto-rig placed, if one landed in the wrong spot (an elbow "
                                  + "outside the arm, a knee too high). The dots show the model standing at rest.")
                    onClicked: EditorState.preview.poseMode = root.poseMode === "rig" ? "" : "rig"
                }
                ThemedChip {
                    visible: root.poseMode === "rig"
                    text: qsTr("Mirror")
                    chipHeight: Theme.controlHeightSm
                    selected: EditorState.preview.rigMirror
                    tooltip: qsTr("Move the matching joint on the other side too")
                    onClicked: EditorState.preview.rigMirror = !EditorState.preview.rigMirror
                }
                IconButton {
                    id: reRigButton
                    visible: root.poseMode === "rig"
                    glyph: Theme.icons.wand
                    buttonSize: Theme.controlHeightSm
                    tooltip: qsTr("Auto-rig again (puts every joint back where Dafin found it)")
                    onClicked: autoRigMenu.popup(reRigButton, 0, reRigButton.height)
                }
                IconButton {
                    visible: root.poseMode === "rig"
                    glyph: Theme.icons.trash
                    buttonSize: Theme.controlHeightSm
                    tooltip: qsTr("Remove the rig, and the poses made with it")
                    onClicked: {
                        EditorState.preview.poseMode = ""
                        EditorState.removeModel3dAutoRig(root.track, root.clip)
                    }
                }

                // Animation
                ThemedComboBox {
                    visible: root.hasRig && !!root.rig.animations && root.rig.animations.length > 0
                    implicitHeight: Theme.controlHeightSm
                    width: Math.min(180, Math.max(96, widestContentWidth))
                    model: root.rig.animations ? root.rig.animations.map(a => a.name || qsTr("Animation")) : []
                    currentIndex: root.rig.animation !== undefined ? root.rig.animation : 0
                    tooltip: qsTr("The animation the model plays when the timeline plays")
                    onActivated: EditorState.setModel3dOptions(root.track, root.clip, { animation: currentIndex })
                }
                IconButton {
                    visible: root.hasRig
                    glyph: Theme.icons.upload
                    buttonSize: Theme.controlHeightSm
                    tooltip: qsTr("Add an animation from a file (a GLB with an animation, such as one downloaded "
                                  + "from Meshy). You can also drop the file onto the model in the preview.")
                    onClicked: animationDialog.open()
                }
            }
        }
    }

    ThemedContextMenu {
        id: autoRigMenu
        ThemedMenuItem {
            text: qsTr("Character (two legs, two arms)")
            onTriggered: root.autoRig("humanoid")
        }
        ThemedMenuItem {
            text: qsTr("Chain (tail, snake, plant, rope)")
            onTriggered: root.autoRig("chain")
        }
    }

    FileDialog {
        id: animationDialog
        title: qsTr("Add an animation")
        nameFilters: [qsTr("3D models with animation (*.glb *.gltf *.zip)")]
        onAccepted: root.addAnimation(selectedFile)
    }
}
