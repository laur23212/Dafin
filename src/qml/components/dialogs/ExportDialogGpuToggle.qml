import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: the GPU Acceleration switch, as in Filmora. On means the export runs on the graphics
// card's video encoder (NVIDIA, AMD, Intel, VAAPI...) for the chosen format, and the line under it
// names the encoder in use, so it is clear that it is really active. Off uses the processor.
// Shown only when the format has a GPU encoder on this computer. It starts as Settings ›
// Performance › GPU Acceleration says (on by default) and changes the current export only.
Column {
    id: section
    required property var dialog

    width: parent.width
    spacing: Theme.spacingSm
    visible: dialog.exportMode === "video" && dialog.gpuSwitchAvailable
    height: visible ? implicitHeight : 0

    ThemedSwitch {
        text: qsTr("GPU Acceleration")
        checked: section.dialog.gpuActive
        tooltip: qsTr("Encode on the graphics card. Much faster than the processor; the file is the same format.")
        onToggled: {
            // This export only; the default is Settings › Performance › GPU Acceleration.
            section.dialog.gpuWanted = checked
            section.dialog.setGpuAcceleration(checked)
            checked = Qt.binding(function () { return section.dialog.gpuActive })
        }
    }

    ThemedLabel {
        width: parent.width
        size: "sm"
        wrapMode: Text.WordWrap
        text: section.dialog.gpuActive
              ? qsTr("Active: encoding on the GPU with %1.").arg(section.dialog.currentVideoCodec.label || "")
              : qsTr("Off for this export: encoding on the processor. Turn it on to use %1. (On by default; change that in Settings › Performance.)")
                    .arg(section.dialog.gpuCodec ? section.dialog.gpuCodec.label : "")
    }
}
