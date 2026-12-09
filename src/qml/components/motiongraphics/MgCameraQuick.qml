pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: the Camera tab's beginner block (docs/motion-graphics-workspace.md): the five moves as chips, each
// with "parallax changes" / "no parallax", Duration and Intensity sliders that re-apply the chosen move, and
// motion blur as Off / Crisp / Natural / Long. "More" opens the full camera panel of the Scene Title camera
// UI (focal length, rotation, shake): Pro only. Everything goes through the camera tools (apply_camera_preset,
// add_scene_camera, set_motion_blur), one undo step each.
ColumnLayout {
    id: root
    required property SceneContext ctx
    readonly property bool pro: EditorState.motionGraphics.mode === "pro"

    property string move: "static"
    property real duration: 2.0
    property real intensity: 1.0
    property bool more: false

    readonly property var infos: ctx.ask("presetInfos", ({})) || []
    readonly property var blur: ctx.ask("blurState", ({})) || ({})

    spacing: Theme.spacingSm

    function apply() {
        const args = { preset: root.move, start: 0, duration: root.duration, intensity: root.intensity }
        ctx.run(ctx.hasCamera ? "apply_camera_preset" : "add_scene_camera", args)
    }

    ThemedLabel { tone: "default"; font.weight: Font.DemiBold; text: qsTr("Camera move") }
    Flow {
        Layout.fillWidth: true
        spacing: Theme.spacingSm
        Repeater {
            model: root.infos
            delegate: ThemedChip {
                required property var modelData
                objectName: "mgMove_" + modelData.id
                text: modelData.label
                selected: root.move === modelData.id
                tooltip: modelData.summary + "  (" + modelData.parallax + ")"
                onClicked: { root.move = modelData.id; root.apply() }
            }
        }
    }
    ThemedLabel {
        objectName: "mgParallaxNote"
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.accent
        text: {
            const i = root.infos.find(x => x.id === root.move)
            return i ? (i.parallax === "parallax changes"
                        ? qsTr("Parallax changes: near things move more than far ones, so it feels 3D.")
                        : qsTr("No parallax: the whole picture moves as one flat image."))
                     : ""
        }
    }

    ThemedLabel { text: qsTr("Duration: %1 s").arg(root.duration.toFixed(1)) }
    ThemedSlider {
        objectName: "mgMoveDuration"
        Layout.fillWidth: true
        from: 0.5; to: Math.max(1, ctx.duration || 6); stepSize: 0.1
        value: root.duration
        defaultValue: 2.0
        label: qsTr("How long the move takes, from the start of the graphic.")
        onMoved: root.duration = value
        onPressedChanged: if (!pressed && ctx.hasCamera) root.apply()
    }
    ThemedLabel { text: qsTr("Intensity: %1×").arg(root.intensity.toFixed(2)) }
    ThemedSlider {
        objectName: "mgMoveIntensity"
        Layout.fillWidth: true
        from: 0.1; to: 3.0; stepSize: 0.05
        value: root.intensity
        defaultValue: 1.0
        label: qsTr("How big the move is. 1 is the preset as designed.")
        onMoved: root.intensity = value
        onPressedChanged: if (!pressed && ctx.hasCamera) root.apply()
    }

    ThemedLabel { tone: "default"; font.weight: Font.DemiBold; text: qsTr("Motion blur") }
    Row {
        objectName: "mgBlurSegments"
        spacing: 0
        Repeater {
            model: [{ id: "off", label: qsTr("Off") }, { id: "crisp", label: qsTr("Crisp") },
                    { id: "natural", label: qsTr("Natural") }, { id: "long", label: qsTr("Long") }]
            delegate: ThemedToggleButton {
                required property var modelData
                text: modelData.label
                checked: (root.blur.enabled ? root.blur.preset : "off") === modelData.id
                tooltip: modelData.id === "off" ? qsTr("Every frame sharp.")
                         : qsTr("Fast moves smear a little, like a film camera. Shown in the export; the preview stays sharp to stay fast.")
                onClicked: ctx.run("set_motion_blur", { preset: modelData.id, quality: "normal" })
            }
        }
    }

    ThemedButton {
        visible: root.pro
        variant: "ghost"
        glyph: root.more ? Theme.icons.chevronDown : Theme.icons.chevronRight
        text: qsTr("More (focal length, rotation, shake)")
        onClicked: root.more = !root.more
    }
    SceneCameraPanel {
        visible: root.pro && root.more
        Layout.fillWidth: true
        ctx: root.ctx
    }
    RowLayout {
        Layout.fillWidth: true
        ThemedButton {
            variant: "ghost"
            glyph: Theme.icons.reset
            text: qsTr("Reset camera")
            enabled: ctx.hasCamera
            tooltip: qsTr("Back to a camera that does not move.")
            onClicked: { root.move = "static"; root.duration = 2.0; root.intensity = 1.0; ctx.run("apply_camera_preset", { preset: "static" }) }
        }
    }
    ThemedLabel {
        visible: ctx.lastError !== ""
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.destructive
        text: ctx.lastError
    }
}
