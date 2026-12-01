import QtQuick
import QtQuick.Layouts
import Drift
import "ExportQualityTiers.js" as Tiers

// Quality dropdown for the export dialog: Low / Medium / High / Excessive / Native tiers whose
// bitrates come from the table in ExportQualityTiers.js and adapt to the export size, frame rate
// and codec. Picking a tier sets the video bitrate (and Bitrate rate control); changing the size,
// frame rate or codec afterwards re-applies it. Typing a bitrate by hand returns to "Custom".
Column {
    id: root

    required property var dialog

    width: parent.width
    spacing: Theme.spacingSm
    visible: dialog.videoSupportsBitrate && !dialog.videoLossless
    height: visible ? implicitHeight : 0

    // ---- inputs ------------------------------------------------------------------------------
    readonly property var exportSize: {
        var list = dialog.scaleOptions
        for (var i = 0; i < list.length; ++i)
            if (list[i].id === dialog.scaleId)
                return { width: list[i].width, height: list[i].height }
        return dialog.projectSize()
    }
    readonly property var autoStandard: Tiers.standardForSize(exportSize.width, exportSize.height)
    readonly property var standard: dialog.qualityStandardId === "auto"
                                    ? autoStandard : Tiers.standardById(dialog.qualityStandardId)
    readonly property real fps: dialog.fpsNum > 0 ? dialog.fpsNum / Math.max(1, dialog.fpsDen)
                                                  : EditorState.projectFile.projectFps()
    readonly property real seconds: dialog.exportWorkAreaOnly && EditorState.workAreaActive
                                    ? Math.max(0, EditorState.workAreaOutSeconds - EditorState.workAreaInSeconds)
                                    : EditorState.durationSeconds
    property int nativeKbps: 0

    readonly property real factor: Tiers.fpsFactor(fps) * Tiers.codecFactor(dialog.videoCodecId)
    readonly property var resolved: dialog.qualityTierId === ""
                                    ? null
                                    : Tiers.resolve(standard, dialog.qualityTierId, dialog.videoCodecId, fps, nativeKbps)
    readonly property int tierKbps: resolved && resolved.available
                                    ? Math.max(100, Math.min(100000, resolved.kbps)) : 0
    readonly property var tierInfo: {
        for (var i = 0; i < Tiers.TIERS.length; ++i)
            if (Tiers.TIERS[i].id === dialog.qualityTierId)
                return Tiers.TIERS[i]
        return null
    }

    // Combo rows: "Custom" first, then the tiers, each with its range for the current settings.
    readonly property var tierModel: {
        var rows = [{ id: "", text: qsTr("Custom (set the bitrate yourself)") }]
        for (var i = 0; i < Tiers.TIERS.length; ++i) {
            var t = Tiers.TIERS[i]
            var r = Tiers.resolve(standard, t.id, dialog.videoCodecId, fps, nativeKbps)
            var range = Tiers.rangeText(r)
            rows.push({ id: t.id, text: qsTr(t.label) + (range.length ? "  ·  " + range : "") })
        }
        return rows
    }
    readonly property var standardChoices: {
        var rows = [{ id: "auto", label: qsTr("Auto · %1").arg(autoStandard.label) }]
        for (var i = 0; i < Tiers.STANDARDS.length; ++i)
            rows.push({ id: Tiers.STANDARDS[i].id, label: Tiers.STANDARDS[i].label })
        return rows
    }

    function refreshNative() {
        nativeKbps = EditorState.exportNativeBitrateKbps()
    }

    function applyTier() {
        if (tierKbps <= 0)
            return
        dialog.qualityAppliedKbps = tierKbps
        dialog.videoBitrateKbps = tierKbps
        dialog.platformPresetId = ""
        if (dialog.videoSupportsBitrate && !dialog.videoLossless)
            dialog.rateControl = "bitrate"
    }

    onTierKbpsChanged: {
        if (dialog.qualityTierId !== "")
            applyTier()
    }
    onVisibleChanged: if (visible) refreshNative()
    Component.onCompleted: refreshNative()

    // ---- UI ----------------------------------------------------------------------------------
    ThemedLabel {
        text: qsTr("Quality")
    }

    ThemedLabel {
        width: parent.width
        size: "sm"
        text: qsTr("Video bitrates depend heavily on the codec used (H.264 vs. newer H.265/HEVC or AV1) and the frame rate (24/30fps vs. 60fps).")
    }

    ThemedLabel {
        text: qsTr("Standard")
        size: "sm"
    }

    Flow {
        width: parent.width
        spacing: Theme.spacingMd

        Repeater {
            model: root.standardChoices

            delegate: ThemedChip {
                required property var modelData
                text: modelData.label
                selected: dialog.qualityStandardId === modelData.id
                tooltip: modelData.id === "auto"
                         ? qsTr("Pick the standard from the export size (%1×%2)")
                           .arg(root.exportSize.width).arg(root.exportSize.height)
                         : qsTr("Show the tiers for this standard")
                onClicked: dialog.qualityStandardId = modelData.id
            }
        }
    }

    ThemedComboBox {
        id: tierCombo
        width: parent.width
        textRole: "text"
        valueRole: "id"
        model: root.tierModel
        currentIndex: {
            for (var i = 0; i < root.tierModel.length; ++i)
                if (root.tierModel[i].id === dialog.qualityTierId)
                    return i
            return 0
        }
        onActivated: function (index) {
            dialog.qualityTierId = root.tierModel[index].id
            if (dialog.qualityTierId !== "")
                root.applyTier()
        }
    }

    // Details for the selected tier.
    Column {
        width: parent.width
        spacing: Theme.spacingSm
        visible: !!root.tierInfo
        height: visible ? implicitHeight : 0

        ThemedLabel {
            width: parent.width
            size: "sm"
            tone: "default"
            text: root.tierInfo ? qsTr(root.tierInfo.summary) : ""
        }

        ThemedLabel {
            width: parent.width
            size: "sm"
            text: root.tierInfo ? qsTr("+ %1").arg(qsTr(root.tierInfo.pros)) : ""
        }

        ThemedLabel {
            width: parent.width
            size: "sm"
            text: root.tierInfo ? qsTr("– %1").arg(qsTr(root.tierInfo.cons)) : ""
        }

        ThemedLabel {
            width: parent.width
            size: "sm"
            tone: "default"
            visible: !!root.resolved && root.resolved.available
            height: visible ? implicitHeight : 0
            text: qsTr("Sets %1 · estimated file size about %2")
                  .arg(Tiers.fmtMbps(root.tierKbps / 1000))
                  .arg(Tiers.fmtBytes(Tiers.estimateBytes(root.tierKbps, dialog.audioBitrateKbps, root.seconds)))
        }

        ThemedLabel {
            width: parent.width
            size: "sm"
            visible: !!root.resolved && root.resolved.available && root.resolved.id !== "native"
                     && Math.abs(root.factor - 1) > 0.01
            height: visible ? implicitHeight : 0
            text: qsTr("Adjusted for %1 at %2 fps (×%3 against the H.264 24/30 fps table).")
                  .arg(Tiers.codecFamilyLabel(dialog.videoCodecId))
                  .arg(Math.round(root.fps * 100) / 100)
                  .arg(Math.round(root.factor * 100) / 100)
        }

        ThemedLabel {
            width: parent.width
            size: "sm"
            color: Theme.c.toast.warning
            visible: dialog.qualityTierId === "native" && !!root.resolved && !root.resolved.available
            height: visible ? implicitHeight : 0
            text: qsTr("No video bitrate could be read from the media on the timeline, so Native has nothing to match. Pick another tier.")
        }

        ThemedLabel {
            width: parent.width
            size: "sm"
            color: Theme.c.toast.warning
            visible: dialog.qualityTierId === "native" && !!root.resolved && root.resolved.available
                     && Tiers.nativeIsHuge(root.standard, root.tierKbps, root.seconds,
                                           dialog.audioBitrateKbps, dialog.videoCodecId, root.fps)
            height: visible ? implicitHeight : 0
            text: qsTr("Heads up: the footage on your timeline is very high bitrate, so this export will be huge (about %1). High is usually enough.")
                  .arg(Tiers.fmtBytes(Tiers.estimateBytes(root.tierKbps, dialog.audioBitrateKbps, root.seconds)))
        }
    }
}
