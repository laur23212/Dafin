import QtQuick
import Drift
import "ExportQualityTiers.js" as Tiers

// Dafin: "Duration: 00:14:12   Size: 24.4 GB (estimated)", next to the Export button, as in
// Filmora. The size is a guess from the bitrate and the length; it says so.
Row {
    id: summary
    required property var dialog

    spacing: Theme.spacingXl

    ThemedLabel {
        anchors.verticalCenter: parent.verticalCenter
        size: "sm"
        text: qsTr("Duration: %1").arg(Tiers.fmtDuration(summary.dialog.exportSeconds))
    }
    ThemedLabel {
        anchors.verticalCenter: parent.verticalCenter
        size: "sm"
        visible: !summary.dialog.isGifExport
        text: qsTr("Size: %1 (estimated)").arg(Tiers.fmtBytes(summary.dialog.estimatedBytes))
    }
}
