import QtQuick
import QtQuick.Window
import Drift

// Canvas size, frame rate, and crop. Shared by the header Video dialog and Android Settings.
Column {
    id: root

    spacing: Theme.spacingLg

    signal cropStarted()
    signal layoutChooserOpened()

    property int canvasW: { void EditorState.tracksRevision; return EditorState.projectFile.projectWidth() }
    property int canvasH: { void EditorState.tracksRevision; return EditorState.projectFile.projectHeight() }
    property int canvasFps: { void EditorState.tracksRevision; return EditorState.projectFile.projectFps() }

    readonly property var canvasPresets: [
        { label: qsTr("Custom"), w: 0, h: 0 },
        { label: "1920×1080 (16:9)", w: 1920, h: 1080 },
        { label: "3840×2160 (4K)", w: 3840, h: 2160 },
        { label: "1080×1920 (9:16)", w: 1080, h: 1920 },
        { label: "1080×1080 (1:1)", w: 1080, h: 1080 },
        { label: "1440×1080 (4:3)", w: 1440, h: 1080 }
    ]

    ThemedButton {
        width: parent.width
        variant: "secondary"
        glyph: Theme.icons.ratio
        text: qsTr("Choose layout…")
        tooltip: qsTr("Pick a platform template (YouTube, Instagram, TikTok, …) and quality")
        enabled: !EditorState.preview.canvasCropMode
        onClicked: {
            if (ShellBridge.main && ShellBridge.main.openLayoutChooser)
                ShellBridge.main.openLayoutChooser()
            root.layoutChooserOpened()
        }
    }

    ThemedComboBox {
        width: parent.width
        enabled: !EditorState.preview.canvasCropMode
        model: root.canvasPresets.map(function (p) { return p.label })
        tooltip: qsTr("Change the video size. Clips keep their current size and position.")
        currentIndex: {
            const presets = root.canvasPresets
            for (var i = 1; i < presets.length; ++i) {
                if (presets[i].w === root.canvasW && presets[i].h === root.canvasH)
                    return i
            }
            return 0
        }
        onActivated: {
            const preset = root.canvasPresets[currentIndex]
            if (preset.w > 0)
                EditorState.projectFile.setProjectResolution(preset.w, preset.h)
        }
    }

    // Dafin: a 360° / 180° / VR project (docs/pilot-keyframe-camera.md, "360° output"). The export
    // writes an equirectangular panorama of the scene round the camera, titles undistorted in any
    // 360° player; VR renders each eye from its own position. Choosing one also gives the frame the
    // shape it needs (2:1 per eye for 360°, 1:1 for 180°), keeping its width.
    Column {
        id: panoramaControls
        width: parent.width
        spacing: Theme.spacingSm
        readonly property var info: {
            void EditorState.tracksRevision
            return EditorState.projectPanorama()
        }
        function apply(patch) {
            if (!EditorState.setProjectPanorama(patch))
                return
            const next = EditorState.projectPanorama()
            const size = next.suggestedSize || {}
            if (next.mode !== "flat" && size.width > 0 && size.height > 0
                    && (size.width !== root.canvasW || size.height !== root.canvasH))
                EditorState.projectFile.setProjectResolution(size.width, size.height)
        }

        ThemedLabel { text: qsTr("Output") }
        ThemedComboBox {
            width: parent.width
            enabled: !EditorState.preview.canvasCropMode
            readonly property var values: ["flat", "360", "180"]
            model: [qsTr("Flat video (what the camera sees)"), qsTr("360° video"), qsTr("180° video (VR180)")]
            tooltip: qsTr("360° and 180° export the whole scene round the camera as a panorama: titles and clips you place come out undistorted in any 360° player and on YouTube. The preview stays a normal view; look around with the Pilot camera.")
            currentIndex: Math.max(0, values.indexOf(panoramaControls.info.mode || "flat"))
            onActivated: panoramaControls.apply({ "mode": values[currentIndex] })
        }
        ThemedComboBox {
            width: parent.width
            visible: (panoramaControls.info.mode || "flat") !== "flat"
            enabled: !EditorState.preview.canvasCropMode
            readonly property var values: ["mono", "top-bottom", "side-by-side"]
            model: [qsTr("Mono"), qsTr("VR stereo: top-bottom (left eye on top)"), qsTr("VR stereo: side-by-side")]
            tooltip: qsTr("VR stereo renders the scene once per eye, so titles sit at a real depth in the headset")
            currentIndex: Math.max(0, values.indexOf(panoramaControls.info.stereo || "mono"))
            onActivated: panoramaControls.apply({ "stereo": values[currentIndex] })
        }
        Row {
            width: parent.width
            visible: (panoramaControls.info.stereo || "mono") !== "mono" && (panoramaControls.info.mode || "flat") !== "flat"
            spacing: Theme.spacingSm
            ThemedLabel {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Eye distance")
            }
            ThemedNumberField {
                width: parent.width / 2
                from: 10
                to: 200
                step: 1
                decimals: 0
                unit: "mm"
                // 100 px is a metre, so a px is 10 mm.
                value: (panoramaControls.info.eyeDistance || 6.4) * 10
                onEdited: v => panoramaControls.apply({ "eyeDistance": v / 10 })
            }
        }
    }

    Row {
        width: parent.width
        spacing: Theme.spacingLg

        Column {
            width: (parent.width - parent.spacing) / 2
            spacing: Theme.spacingSm
            ThemedLabel { text: qsTr("Width") }
            ThemedNumberField {
                width: parent.width
                enabled: !EditorState.preview.canvasCropMode
                from: 16
                to: 7680
                step: 2
                unit: "px"
                value: root.canvasW
                onEdited: v => EditorState.projectFile.setProjectResolution(v, root.canvasH)
            }
        }

        Column {
            width: (parent.width - parent.spacing) / 2
            spacing: Theme.spacingSm
            ThemedLabel { text: qsTr("Height") }
            ThemedNumberField {
                width: parent.width
                enabled: !EditorState.preview.canvasCropMode
                from: 16
                to: 4320
                step: 2
                unit: "px"
                value: root.canvasH
                onEdited: v => EditorState.projectFile.setProjectResolution(root.canvasW, v)
            }
        }
    }

    Column {
        width: (parent.width - Theme.spacingLg) / 2
        spacing: Theme.spacingSm
        ThemedLabel { text: qsTr("Frames per second") }
        ThemedNumberField {
            width: parent.width
            enabled: !EditorState.preview.canvasCropMode
            from: 1
            to: 240
            unit: "fps"
            value: root.canvasFps
            onEdited: v => EditorState.projectFile.setProjectFps(v)
        }
    }

    ThemedButton {
        width: parent.width
        variant: EditorState.preview.canvasCropMode ? "primary" : "secondary"
        glyph: Theme.icons.crop
        text: EditorState.preview.canvasCropMode ? qsTr("Cancel crop") : qsTr("Crop video size")
        tooltip: qsTr("Drag the preview edges to change what’s included")
        onClicked: {
            const starting = !EditorState.preview.canvasCropMode
            EditorState.preview.canvasCropMode = starting
            if (starting)
                root.cropStarted()
        }
    }

    ThemedLabel {
        width: parent.width
        wrapMode: Text.WordWrap
        text: qsTr("Changing size doesn’t shrink your clips — anything outside the new edges is cut off.")
    }

    ThemedLabel {
        width: parent.width
        wrapMode: Text.WordWrap
        text: qsTr("Clips keep their length. A higher rate samples more pictures per second from the same footage.")
    }
}
