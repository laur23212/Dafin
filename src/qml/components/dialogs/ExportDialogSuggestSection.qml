import QtQuick
import Drift
import "ExportQualityTiers.js" as Tiers
import "ExportSuggest.js" as Suggest

// Dafin: "Match my files" and "Recommended", above the Format grid. Each says exactly what it will
// export with, and where that comes from. Ticking one fills in the settings below it; changing one of
// them by hand, or unticking, lets go of it (ExportDialog.applySuggestion / settleSuggestion).
Column {
    id: section
    required property var dialog

    readonly property bool audioOnly: dialog.isAudioOnly
    readonly property bool hasFiles: audioOnly ? dialog.suggestMatch.sound : dialog.suggestMatch.picture

    width: parent.width
    spacing: Theme.spacingMd
    visible: dialog.exportTab === "local" && !dialog.isGifExport && (dialog.suggestLoading || hasFiles)
    height: visible ? implicitHeight : 0

    // "MP4 · H.264 · 3840×2160 · 25 fps · 100 Mbps video · AAC 320 kbps sound · about 1.2 GB"
    function settingsText(plan) {
        var d = section.dialog
        var parts = [d.currentFormat ? d.currentFormat.suffix.toUpperCase() : ""]
        var audioKbps = plan.sound ? plan.audioKbps : d.audioBitrateKbps
        var bytes = 0
        if (!audioOnly) {
            parts.push(d.currentVideoCodec.label || d.videoCodecId)
            parts.push(plan.width + "×" + plan.height)
            parts.push(qsTr("%1 fps").arg(Math.round(plan.fps * 1000) / 1000))
            if (d.videoLossless) {
                parts.push(qsTr("lossless video"))
            } else if (!d.videoSupportsBitrate) {
                parts.push(qsTr("RF %1 video").arg(d.crf))
            } else {
                parts.push(qsTr("%1 video").arg(Tiers.fmtMbps(plan.videoKbps / 1000)))
                bytes = Tiers.estimateBytes(plan.videoKbps, audioKbps, d.exportSeconds)
            }
        }
        var sound = d.currentAudioCodec.label || d.audioCodecId
        if (d.audioLossless) {
            parts.push(qsTr("%1 sound").arg(sound))
        } else {
            parts.push(qsTr("%1 %2 kbps sound").arg(sound).arg(audioKbps))
            if (audioOnly)
                bytes = audioKbps * 1000 / 8 * d.exportSeconds * 1.02
        }
        if (bytes > 0)
            parts.push(qsTr("about %1").arg(Tiers.fmtBytes(bytes)))
        // Lines break between the parts, never inside one ("452 / MB").
        return parts.filter(function (p) { return p !== "" })
                    .map(function (p) { return p.replace(/ /g, "\u00a0") }).join("\u00a0· ")
    }

    function whatText(what) {
        return what === "size" ? qsTr("size") : what === "fps" ? qsTr("frame rate")
             : what === "video" ? qsTr("video bitrate") : qsTr("sound")
    }

    function notes(plan) {
        var out = []
        if (!audioOnly) {
            if (plan.belowProject)
                out.push(qsTr("Smaller than your project (%1×%2), because your files are.")
                         .arg(section.dialog.projectSize().width).arg(section.dialog.projectSize().height))
            if (plan.videoLimited && !section.dialog.videoLossless)
                out.push(qsTr("Your files have more video bitrate, but 100 Mbps is the most Dafin exports."))
            if (plan.videoGuessed && !section.dialog.videoLossless)
                out.push(qsTr("Your files don't say their video bitrate, so this is the High quality level."))
        }
        if (plan.sound && plan.losslessSound && plan.kind === "match" && !section.dialog.audioLossless)
            out.push(qsTr("Your files have uncompressed sound; 320 kbps is the closest to it."))
        return out
    }

    function matchReason(plan) {
        var list = Suggest.sources(plan)
        if (audioOnly)
            list = list.filter(function (s) { return s.what.indexOf("sound") >= 0 })
        var lines
        if (audioOnly || list.length === 1) {
            lines = [plan.fileCount === 1 ? qsTr("The same as your file, %1.").arg(list[0].file)
                                          : qsTr("The highest among your files, from %1.").arg(list[0].file)]
        } else {
            var parts = list.map(function (s) {
                return qsTr("%1 from %2").arg(s.what.map(whatText).join(", ")).arg(s.file)
            })
            lines = [qsTr("The highest among your files: %1.").arg(parts.join("; "))]
        }
        return lines.concat(notes(plan)).join(" ")
    }

    function recommendedReason(plan) {
        var lines = [plan.fileCount === 1
                     ? qsTr("Based on your file.")
                     : qsTr("The average of your %1 files, counting longer ones more.").arg(plan.fileCount)]
        if (!audioOnly && plan.videoTrimmed && !section.dialog.videoLossless)
            lines.push(qsTr("The video bitrate is kept to where more is hard to see at this size, so the file is smaller."))
        return lines.concat(notes(plan)).join(" ")
    }

    ThemedLabel {
        text: qsTr("From the files on your timeline")
    }

    ThemedLabel {
        width: parent.width
        visible: section.dialog.suggestLoading
        size: "sm"
        text: qsTr("Reading your files…")
    }

    component Choice: Column {
        id: choice
        property string suggestion
        property string label
        property string settings
        property string reason

        width: parent ? parent.width : 0
        spacing: Theme.spacingXs

        ThemedCheckBox {
            id: box
            width: parent.width
            text: choice.label
            tooltip: choice.settings
            checked: section.dialog.suggestionId === choice.suggestion
            onToggled: section.dialog.applySuggestion(checked ? choice.suggestion : "")
        }
        ThemedLabel {
            x: box.indicator.width + box.spacing
            width: parent.width - x
            size: "sm"
            tone: "default"
            wrapMode: Text.WordWrap
            text: choice.settings
        }
        ThemedLabel {
            x: box.indicator.width + box.spacing
            width: parent.width - x
            size: "sm"
            wrapMode: Text.WordWrap
            text: choice.reason
        }
    }

    Choice {
        visible: !section.dialog.suggestLoading
                 && (section.audioOnly ? section.dialog.suggestMatch.sound : section.dialog.suggestMatch.picture)
        suggestion: "match"
        label: qsTr("Match my best files (highest quality)")
        settings: visible ? section.settingsText(section.dialog.suggestMatch) : ""
        reason: visible ? section.matchReason(section.dialog.suggestMatch) : ""
    }

    Choice {
        visible: !section.dialog.suggestLoading
                 && (section.audioOnly ? section.dialog.suggestRecommended.sound
                                       : section.dialog.suggestRecommended.picture)
        suggestion: "recommended"
        label: qsTr("Recommended")
        settings: visible ? section.settingsText(section.dialog.suggestRecommended) : ""
        reason: visible ? section.recommendedReason(section.dialog.suggestRecommended) : ""
    }
}
