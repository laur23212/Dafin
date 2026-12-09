import QtQuick
import Drift

// Dafin: motion blur for the whole title. The composition switch turns it on; Crisp 90°, Natural 180° and
// Long 270° say how long the shutter stays open; Quality says how many in-between pictures are blended
// (more is smoother and slower). The paused preview always blends 4 pictures at half size (and playback
// draws no blur), also in compatibility mode where the blur is drawn by the CPU; the panel says what the
// final render will use.
Column {
    id: root

    required property SceneContext ctx
    spacing: Theme.spacingSm

    readonly property var state: {
        void ctx.rev
        return ctx.ask("blurState", ({})) || ({})
    }
    readonly property var presets: ctx.ask("blurPresets", ({})) || []
    readonly property var qualities: ctx.ask("blurQualities", ({})) || []
    readonly property bool on: state.enabled === true
    readonly property var quality: qualities.find(q => q.id === state.quality) || null

    function setPreset(id) { ctx.run("set_motion_blur", { preset: id, quality: state.quality && state.quality !== "custom" ? state.quality : "normal" }) }

    Row {
        spacing: Theme.spacingSm
        ThemedSwitch {
            checked: root.on
            tooltip: qsTr("Smears fast movement the way a real camera does. Turn it off for crisp frames.")
            onToggled: root.setPreset(checked ? "natural" : "off")
        }
        ThemedLabel { anchors.verticalCenter: parent.verticalCenter; tone: "default"; text: qsTr("Motion blur") }
    }

    Flow {
        width: parent.width
        spacing: Theme.spacingSm
        enabled: root.on
        Repeater {
            model: root.presets.filter(p => p.id !== "off")
            delegate: ThemedButton {
                required property var modelData
                text: modelData.label
                checkable: true
                checked: root.state.preset === modelData.id
                tooltip: modelData.text
                onClicked: root.setPreset(modelData.id)
            }
        }
    }

    ThemedLabel { visible: root.on; text: qsTr("Quality") }
    Flow {
        width: parent.width
        spacing: Theme.spacingSm
        visible: root.on
        Repeater {
            model: root.qualities
            delegate: ThemedButton {
                required property var modelData
                text: modelData.label
                checkable: true
                checked: root.state.quality === modelData.id
                tooltip: modelData.text
                onClicked: ctx.run("set_motion_blur", { preset: root.state.preset === "custom" ? "natural" : root.state.preset, quality: modelData.id })
            }
        }
    }

    SceneField {
        width: parent.width
        visible: root.on
        label: qsTr("Shutter phase")
        tooltip: qsTr("Shifts the blur earlier or later in each frame. 0 is centred on the frame.")
        value: root.state.shutterPhaseDeg || 0
        from: -180; to: 180; step: 1; decimals: 0; unit: "°"
        onEdited: v => ctx.run("set_motion_blur", { preset: root.state.preset === "custom" ? "natural" : root.state.preset, quality: root.state.quality === "custom" ? "normal" : root.state.quality, phase_deg: v })
    }

    ThemedLabel {
        width: parent.width
        wrapMode: Text.WordWrap
        visible: root.on
        text: (root.quality ? root.quality.text : "")
              + (root.state.samples > 4 ? "\n" + (EditorState.motionGraphics && EditorState.motionGraphics.previewBlur ? qsTr("While paused, the preview shows a quick 4-picture blur (none while playing). The final render uses %1.") : qsTr("The preview shows no blur, to stay fast. The final render uses %1.")).arg(root.state.samples) : "")
    }

    ThemedButton {
        visible: root.on
        variant: "ghost"
        glyph: Theme.icons.reset
        text: qsTr("Reset motion blur")
        tooltip: qsTr("Turn motion blur off.")
        onClicked: ctx.run("set_motion_blur", { preset: "off" })
    }
}
