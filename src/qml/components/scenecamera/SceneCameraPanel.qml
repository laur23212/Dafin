import QtQuick
import Drift

// Dafin: the Camera panel of a Scene Title. The six things a beginner changes come first — Preset,
// Duration, Start/End, Zoom, Pan, Dolly — and the rest (focal length, rotation, anchor, shake) sits
// under "More". With no camera it is an empty state that says what to do. A change made while the camera
// has keys makes a keyframe at the playhead, and the red "Recording" line says so.
Column {
    id: root

    required property SceneContext ctx
    spacing: Theme.spacingMd

    readonly property var cam: ctx.camera
    readonly property var lane: ctx.hasCamera ? (ctx.ask("cameraLane", ({})) || ({})) : ({})
    readonly property var times: lane.times || []
    property bool more: false

    function setProp(property, value) {
        ctx.run("set_camera_keyframe", { property: property, t: ctx.t, value: value, key: ctx.keying })
    }
    function v3(name) { return Array.isArray(cam[name]) ? cam[name] : (cam[name] && Array.isArray(cam[name].value) ? cam[name].value : [0, 0, 0]) }
    function num(name, fallback) { const v = cam[name]; return typeof v === "number" ? v : (v && typeof v.value === "number" ? v.value : fallback) }
    function setAxis(property, axis, value) {
        const a = root.v3(property).slice()
        a[axis] = value
        root.setProp(property, a)
    }

    // ----- empty state -----
    Column {
        width: parent.width
        spacing: Theme.spacingSm
        visible: !ctx.hasCamera
        ThemedLabel {
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("This title has no camera. A camera lets you zoom, slide or shake the whole picture, and put things at different depths.")
        }
        SceneCameraPresets { width: parent.width; ctx: root.ctx; adding: true }
    }

    // ----- camera -----
    Column {
        width: parent.width
        spacing: Theme.spacingMd
        visible: ctx.hasCamera

        Row {
            spacing: Theme.spacingSm
            Rectangle {
                width: 8; height: 8; radius: 4
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.destructive
                visible: ctx.keying
            }
            ThemedLabel {
                visible: ctx.keying
                text: qsTr("Recording: a change at this time makes a keyframe")
                color: Theme.destructive
            }
        }

        SceneCameraPresets { width: parent.width; ctx: root.ctx; current: "" }

        SceneField {
            width: parent.width
            label: qsTr("Duration (s)")
            tooltip: qsTr("How long the move lasts. A very short move looks like a jump.")
            value: root.times.length > 1 ? root.times[root.times.length - 1] - root.times[0] : 0
            from: 0.1; to: Math.max(0.1, ctx.duration); step: 0.1; decimals: 2
            enabled: root.times.length > 1
            onEdited: v => ctx.run("retime_camera_keys", { from: root.times[root.times.length - 1], to: root.times[0] + v })
        }
        Row {
            width: parent.width
            spacing: Theme.spacingSm
            SceneField {
                width: (parent.width - Theme.spacingSm) / 2
                label: qsTr("Start (s)")
                tooltip: qsTr("When the move starts, in seconds from the start of the title.")
                value: root.times.length ? root.times[0] : 0
                from: 0; to: Math.max(0, ctx.duration); step: 0.1; decimals: 2
                enabled: root.times.length > 1
                onEdited: v => ctx.run("retime_camera_keys", { from: root.times[0], to: v })
            }
            SceneField {
                width: (parent.width - Theme.spacingSm) / 2
                label: qsTr("End (s)")
                tooltip: qsTr("When the move ends. You can also drag its diamond on the Camera lane of the timeline.")
                value: root.times.length ? root.times[root.times.length - 1] : 0
                from: 0; to: Math.max(0, ctx.duration); step: 0.1; decimals: 2
                enabled: root.times.length > 1
                onEdited: v => ctx.run("retime_camera_keys", { from: root.times[root.times.length - 1], to: v })
            }
        }

        SceneField {
            width: parent.width
            label: qsTr("Zoom")
            motionTarget: "camera.zoom"; motionCtx: ctx
            tooltip: qsTr("Closer (above 1) or farther (below 1) without moving the camera: the whole picture scales, so there is no parallax.")
            value: root.num("zoom", 1)
            from: 0.1; to: 20; step: 0.05; decimals: 2
            onEdited: v => root.setProp("zoom", v)
        }
        Row {
            width: parent.width
            spacing: Theme.spacingSm
            SceneField {
                width: (parent.width - Theme.spacingSm) / 2
                label: qsTr("Pan X")
            motionTarget: "camera.anchorWorld.x"; motionCtx: ctx
                tooltip: qsTr("Slide the view left or right. Everything slides together, so there is no parallax.")
                value: root.v3("anchorWorld")[0] - ctx.canvasW / 2
                from: -5000; to: 5000; step: 5; decimals: 0; unit: " px"
                onEdited: v => root.setAxis("anchorWorld", 0, v + ctx.canvasW / 2)
            }
            SceneField {
                width: (parent.width - Theme.spacingSm) / 2
                label: qsTr("Pan Y")
            motionTarget: "camera.anchorWorld.y"; motionCtx: ctx
                tooltip: qsTr("Slide the view up or down.")
                value: root.v3("anchorWorld")[1] - ctx.canvasH / 2
                from: -5000; to: 5000; step: 5; decimals: 0; unit: " px"
                onEdited: v => root.setAxis("anchorWorld", 1, v + ctx.canvasH / 2)
            }
        }
        SceneField {
            width: parent.width
            label: qsTr("Dolly (distance)")
            motionTarget: "camera.position.z"; motionCtx: ctx
            tooltip: qsTr("Move the camera itself closer (a smaller number) or farther. Things near the camera grow faster than far ones: that is parallax.")
            value: -root.v3("position")[2]
            from: 10; to: 20000; step: 10; decimals: 0; unit: " px"
            onEdited: v => root.setAxis("position", 2, -v)
        }

        ThemedButton {
            variant: "ghost"
            glyph: Theme.icons.reset
            text: qsTr("Reset camera")
            tooltip: qsTr("Back to a camera that does not move: no zoom, pan, dolly or shake.")
            onClicked: ctx.run("apply_camera_preset", { preset: "static" })
        }

        ThemedButton {
            variant: "ghost"
            glyph: root.more ? Theme.icons.chevronDown : Theme.icons.plus
            text: root.more ? qsTr("Fewer options") : qsTr("More")
            tooltip: qsTr("Focal length, rotation, anchor and shake.")
            onClicked: root.more = !root.more
        }

        // ----- More -----
        Column {
            width: parent.width
            spacing: Theme.spacingMd
            visible: root.more

            SceneField {
                width: parent.width
                label: qsTr("Focal length")
                tooltip: qsTr("The lens. A longer lens flattens depth; a shorter one exaggerates it.")
                value: root.num("focalLengthPx", ctx.canvasW)
                from: 50; to: 20000; step: 10; decimals: 0; unit: " px"
                onEdited: v => root.setProp("focalLengthPx", v)
            }
            Row {
                width: parent.width
                spacing: Theme.spacingSm
                Repeater {
                    model: [qsTr("Tilt"), qsTr("Turn"), qsTr("Roll")]
                    delegate: SceneField {
                        required property int index
                        required property string modelData
                        width: (parent.width - 2 * Theme.spacingSm) / 3
                        label: modelData
                        tooltip: index === 0 ? qsTr("Tilt the camera up or down, in degrees.")
                               : index === 1 ? qsTr("Turn the camera left or right, in degrees.")
                               : qsTr("Roll the horizon. You can also drag the ring in the Camera tool.")
                        value: root.v3("rotationDeg")[index]
                        from: -180; to: 180; step: 0.5; decimals: 1; unit: "°"
                        onEdited: v => root.setAxis("rotationDeg", index, v)
                    }
                }
            }
            Row {
                width: parent.width
                spacing: Theme.spacingSm
                Repeater {
                    model: [qsTr("Anchor X"), qsTr("Anchor Y"), qsTr("Anchor Z")]
                    delegate: SceneField {
                        required property int index
                        required property string modelData
                        width: (parent.width - 2 * Theme.spacingSm) / 3
                        label: modelData
                        tooltip: qsTr("The point in the scene the camera looks at.")
                        value: root.v3("anchorWorld")[index]
                        from: -20000; to: 20000; step: 5; decimals: 0
                        onEdited: v => root.setAxis("anchorWorld", index, v)
                    }
                }
            }
            Row {
                width: parent.width
                spacing: Theme.spacingSm
                readonly property var shake: root.cam.shake || ({})
                SceneField {
                    width: (parent.width - 2 * Theme.spacingSm) / 3
                    label: qsTr("Shake (px)")
                    tooltip: qsTr("A handheld wobble. 0 is off; 2 is gentle; 20 is rough.")
                    value: (parent.shake.positionAmp || [0])[0]
                    from: 0; to: 200; step: 0.5; decimals: 1
                    onEdited: v => ctx.run("set_camera_shake", { amount_px: v, roll_deg: (parent.parent.shake.rotationAmpDeg || [0, 0, 0])[2], rate_hz: parent.parent.shake.rateHz || 7, seed: parent.parent.shake.seed || 1 })
                }
                SceneField {
                    width: (parent.width - 2 * Theme.spacingSm) / 3
                    label: qsTr("Shake seed")
                    tooltip: qsTr("Which wobble. The same number always shakes the same way, so every render matches.")
                    value: parent.shake.seed || 1
                    from: 0; to: 99999; step: 1; decimals: 0
                    onEdited: v => ctx.run("set_camera_shake", { amount_px: (parent.parent.shake.positionAmp || [0])[0], roll_deg: (parent.parent.shake.rotationAmpDeg || [0, 0, 0])[2], rate_hz: parent.parent.shake.rateHz || 7, seed: Math.round(v) })
                }
                SceneField {
                    width: (parent.width - 2 * Theme.spacingSm) / 3
                    label: qsTr("Shake roll")
                    tooltip: qsTr("How much the shake also rolls the picture, in degrees.")
                    value: (parent.shake.rotationAmpDeg || [0, 0, 0])[2]
                    from: 0; to: 20; step: 0.05; decimals: 2; unit: "°"
                    onEdited: v => ctx.run("set_camera_shake", { amount_px: (parent.parent.shake.positionAmp || [0])[0], roll_deg: v, rate_hz: parent.parent.shake.rateHz || 7, seed: parent.parent.shake.seed || 1 })
                }
            }
            ThemedButton {
                variant: "ghost"
                glyph: Theme.icons.trash
                text: qsTr("Remove camera")
                tooltip: qsTr("Take the camera out of this title. Everything else stays.")
                onClicked: ctx.run("remove_scene_camera", ({}))
            }
        }
    }
}
