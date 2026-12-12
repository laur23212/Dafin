import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: the options of the AI selection tools (Object Selection, Quick Selection), shared by the
// Masking panel and the Video tab's mask section. Selection layers: "Add selection layer" shows
// the whole clip while the next object is picked; "Keep as selection layer" makes the selection a
// new mask row "Selection N" and follows the object through the whole clip (progress and cancel
// here); the preview then shows only what the layers keep.
Column {
    id: controls

    // The clip the selection belongs to (MaskingController::maskTarget), refreshed by the host.
    property var target: ({ kind: "none" })
    // The Video tab lists the clip's layers here; the Masking panel has its own mask stack.
    property bool showLayers: false

    readonly property bool hasClip: target.kind === "clip"
    readonly property bool quickTool: EditorState.preview.maskingTool === "quick"
    readonly property bool busy: EditorState.segmentation.running
    readonly property bool picking: EditorState.segmentation.pickingLayer

    property bool hasSam2: false
    property bool runtimeReady: true
    property var layers: []

    spacing: Theme.spacingSm

    function refresh() {
        const installed = EditorState.segmentation.backends()
        hasSam2 = installed.indexOf("sam2") >= 0
        runtimeReady = Addons.runtimeAvailable()
        // The selection tools are click-to-pick: the people model has no prompt to steer.
        if (hasSam2 && EditorState.segmentation.backend !== "sam2" && !busy)
            EditorState.segmentation.setBackend("sam2", "")
        refreshLayers()
    }

    function refreshLayers() {
        layers = showLayers && hasClip ? EditorState.masking.maskStack(target.track, target.clip) : []
    }

    onTargetChanged: refreshLayers()
    Component.onCompleted: refresh()

    Connections {
        target: Addons
        function onKindChanged(kind) {
            if (kind === "sam2-model" || kind === "onnxruntime")
                controls.refresh()
        }
    }

    Connections {
        target: EditorState
        function onTracksChanged() { controls.refreshLayers() }
    }

    // ---- No model yet ----

    Text {
        visible: !controls.hasSam2
        width: parent.width
        wrapMode: Text.WordWrap
        text: qsTr("Object and Quick Selection use the click-to-pick model.")
        color: Theme.c.maskingPanel.foregroundMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }

    ThemedButton {
        visible: !controls.hasSam2
        width: parent.width
        variant: "primary"
        text: controls.runtimeReady ? qsTr("Add click-to-pick cutout (about 190 MB)") : qsTr("Install AI engine first")
        onClicked: ShellBridge.main.openAddonManager(controls.runtimeReady ? "sam2-model" : "onnxruntime")
    }

    // ---- How to use the tool ----

    Text {
        visible: controls.hasSam2
        width: parent.width
        wrapMode: Text.WordWrap
        text: controls.quickTool
              ? qsTr("Paint over the object: the selection grows along its edges. Ctrl-drag takes away. [ and ] change the size.")
              : qsTr("Hover to see the object, click to select it. Shift-click adds, Ctrl-click takes away, drag a box around an object to select what is inside.")
        color: Theme.c.maskingPanel.foregroundMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }

    RowLayout {
        visible: controls.hasSam2 && controls.quickTool
        width: parent.width
        spacing: Theme.spacingSm

        Text {
            Layout.preferredWidth: 56
            Layout.alignment: Qt.AlignVCenter
            text: qsTr("Size")
            color: Theme.c.maskingPanel.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }

        ThemedSlider {
            id: sizeSlider
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            label: qsTr("Quick Selection size")
            from: 0.5
            to: 50
            valueFormatter: function (v) { return Number(v).toFixed(1) + " %" }
            Binding on value {
                when: !sizeSlider.pressed
                value: EditorState.masking.selectionBrushSize * 100
            }
            onMoved: EditorState.masking.selectionBrushSize = value / 100
        }
    }

    // ---- Selection layers ----

    Text {
        visible: controls.hasSam2 && controls.picking
        width: parent.width
        wrapMode: Text.WordWrap
        text: qsTr("Picking %1: the whole clip is shown. Select the object, then keep it.")
                  .arg(controls.hasClip ? EditorState.segmentation.nextSelectionLayerName(controls.target.track, controls.target.clip) : "")
        color: Theme.c.maskingPanel.foreground
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }

    ThemedButton {
        visible: controls.hasSam2
        width: parent.width
        variant: "primary"
        glyph: Theme.icons.check
        text: qsTr("Keep as selection layer")
        tooltip: qsTr("Make this selection a mask layer of its own and follow the object through the whole clip")
        enabled: controls.hasClip && EditorState.segmentation.hasSubject && !controls.busy
                 && !EditorState.segmentation.previewBusy
        onClicked: EditorState.segmentation.keepSelectionLayer(controls.target.track, controls.target.clip)
    }

    RowLayout {
        visible: controls.hasSam2
        width: parent.width
        spacing: Theme.spacingXs

        ThemedButton {
            Layout.fillWidth: true
            visible: !controls.picking
            glyph: Theme.icons.plus
            text: qsTr("Add selection layer")
            tooltip: qsTr("Show the whole clip again and pick another object")
            enabled: controls.hasClip && EditorState.segmentation.sessionActive && !controls.busy
            onClicked: EditorState.segmentation.beginSelectionLayer()
        }

        ThemedButton {
            Layout.fillWidth: true
            visible: controls.picking
            text: qsTr("Cancel")
            tooltip: qsTr("Back to what the selection layers keep")
            onClicked: EditorState.segmentation.cancelSelectionLayer()
        }

        ThemedButton {
            variant: "secondary"
            text: qsTr("Clear")
            enabled: EditorState.segmentation.sessionPoints.length > 0 && !controls.busy
            onClicked: EditorState.segmentation.clearPoints()
        }
    }

    // ---- Following the object through the clip ----

    Column {
        visible: controls.busy
        width: parent.width
        spacing: Theme.spacingSm

        ThemedProgressBar {
            width: parent.width
            value: EditorState.segmentation.progress
        }

        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            text: EditorState.segmentation.status
            color: Theme.c.maskingPanel.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }

        ThemedButton {
            width: parent.width
            variant: "destructive"
            text: qsTr("Cancel")
            onClicked: EditorState.segmentation.cancel()
        }
    }

    // ---- The clip's layers (Video tab) ----

    Repeater {
        model: controls.showLayers ? controls.layers : []

        delegate: RowLayout {
            id: layerRow
            required property var modelData
            width: controls.width
            spacing: Theme.spacingXs

            IconButton {
                Layout.alignment: Qt.AlignVCenter
                glyph: layerRow.modelData.enabled ? Theme.icons.eye : Theme.icons.eyeOff
                tooltip: layerRow.modelData.enabled ? qsTr("Hide mask") : qsTr("Show mask")
                onClicked: EditorState.masking.setMaskProperty(layerRow.modelData.track, layerRow.modelData.clip,
                                                               "enabled", !layerRow.modelData.enabled)
            }

            Text {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                elide: Text.ElideRight
                text: layerRow.modelData.name
                color: Theme.c.maskingPanel.foreground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
            }

            ThemedToggleButton {
                Layout.alignment: Qt.AlignVCenter
                text: qsTr("Invert")
                tooltip: qsTr("Hide the inside instead of the outside")
                checked: !!layerRow.modelData.invert
                onClicked: EditorState.masking.setMaskProperty(layerRow.modelData.track, layerRow.modelData.clip,
                                                               "invert", !layerRow.modelData.invert)
            }

            IconButton {
                Layout.alignment: Qt.AlignVCenter
                glyph: Theme.icons.trash
                tooltip: qsTr("Delete mask")
                onClicked: EditorState.masking.removeMask(layerRow.modelData.track, layerRow.modelData.clip)
            }
        }
    }
}
