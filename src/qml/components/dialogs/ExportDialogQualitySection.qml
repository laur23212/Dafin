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

    spacing: Theme.spacingSm
    readonly property bool tiersAvailable: dialog.videoSupportsBitrate && !dialog.videoLossless

    // ---- inputs ------------------------------------------------------------------------------
    readonly property var exportSize: dialog.exportSize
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
        // The first row is what Advanced holds: constant quality (RF) by default, or a typed bitrate.
        var rows = [{ id: "", text: dialog.rateControl === "bitrate"
                                    ? qsTr("Custom · %1 kbps").arg(dialog.videoBitrateKbps)
                                    : qsTr("Auto · constant quality (RF %1)").arg(dialog.crf) }]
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
        dialog.socialId = ""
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
    // Dafin: compact, for the Format grid. The standard (3GP ... 8K) follows the export size; the
    // tiers' pros and cons are in the drop-down's tooltip instead of three lines of text.
    ThemedLabel {
        width: parent.width
        visible: !root.tiersAvailable
        height: visible ? implicitHeight : 0
        size: "sm"
        tone: "default"
        text: dialog.videoLossless ? qsTr("Lossless (no quality setting)")
                                   : qsTr("Constant quality · RF %1 (in Advanced)").arg(dialog.crf)
    }

    ThemedComboBox {
        id: tierCombo
        width: parent.width
        visible: root.tiersAvailable
        tooltip: root.tierInfo ? qsTr(root.tierInfo.summary) + "\n+ " + qsTr(root.tierInfo.pros)
                                 + "\n– " + qsTr(root.tierInfo.cons)
                               : qsTr("Low, Medium, High, Excessive or Native set the bitrate for the export size, frame rate and codec")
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
        visible: !!root.tierInfo && root.tiersAvailable
        height: visible ? implicitHeight : 0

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
