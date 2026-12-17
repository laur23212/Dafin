import QtQuick
import QtQuick.Controls.Basic
import Drift
import "ExportQualityTiers.js" as Tiers
import "ExportFormats.js" as Fmt
import "ExportSuggest.js" as Suggest

ThemedDialog {
    id: root

    // Combo and tag fields live in the section components. These aliases keep
    // syncComboIndices() and buildSettings() addressing them by the same names.
    property alias frameRateCombo: formatGrid.frameRateCombo
    property alias gifFrameRateCombo: gifSection.gifFrameRateCombo
    property alias formatCombo: formatGrid.formatCombo
    property alias resolutionCombo: formatGrid.resolutionCombo
    property alias videoCodecCombo: videoSection.videoCodecCombo
    property alias audioCodecCombo: formatGrid.audioCodecCombo
    property alias audioBitrateCombo: formatGrid.audioBitrateCombo
    property alias presetCombo: videoSection.presetCombo
    property alias audioOnlyCodecCombo: audioSection.audioOnlyCodecCombo
    property alias audioOnlyBitrateCombo: formatGrid.audioOnlyBitrateCombo
    property alias tagTitleField: audioSection.tagTitleField
    property alias tagArtistField: audioSection.tagArtistField
    property alias tagAlbumField: audioSection.tagAlbumField
    property alias tagCommentField: audioSection.tagCommentField

    title: qsTr("Export")
    acceptText: qsTr("Export")
    preferredWidth: Theme.dialogWidthLg

    // Dafin: two tabs, as in Filmora. "local" is the file the user describes (format, size, frame
    // rate, quality); "platform" fits the export to a chat app or email limit, or a social site.
    property string exportTab: "local" // "local" | "platform"
    // The Format drop-down (Exporter::containerFormats). Its kind decides which settings show:
    // video formats the picture settings, GIF its own, MP3 / WAV / ... only the audio settings.
    property var formats: []
    property string formatId: "mp4"
    readonly property var currentFormat: {
        for (var i = 0; i < formats.length; ++i)
            if (formats[i].id === formatId)
                return formats[i]
        return null
    }
    readonly property string formatKind: currentFormat ? currentFormat.kind : "video"
    readonly property string exportMode: exportTab === "platform" ? "video" : formatKind
    // The codecs the chosen format takes on this computer, in the catalog's objects.
    function codecsFor(list, ids) {
        var out = []
        if (!ids)
            return out
        for (var i = 0; i < ids.length; ++i) {
            var c = codecById(list, ids[i])
            if (c)
                out.push(c)
        }
        return out
    }
    readonly property var formatVideoCodecs: codecsFor(videoCodecs, currentFormat ? currentFormat.videoCodecs : [])
    readonly property var formatAudioCodecs: codecsFor(audioCodecs, currentFormat ? currentFormat.audioCodecs : [])
    function formatTakes(codecId) {
        if (!currentFormat)
            return true
        return currentFormat.videoCodecs.indexOf(codecId) >= 0 || currentFormat.audioCodecs.indexOf(codecId) >= 0
    }

    property string scaleId: "source"
    property int targetHeight: 0
    property int videoBitrateKbps: 12000

    // Quality dropdown (ExportDialogQualitySection): "" = Auto / Custom, else low | medium | high |
    // excessive | native. qualityStandardId "auto" follows the export size. qualityAppliedKbps is
    // the bitrate the tier last set, so a hand-typed bitrate can be told apart and returns to Custom.
    property string qualityTierId: ""
    property string qualityStandardId: "auto"
    property int qualityAppliedKbps: 0
    onVideoBitrateKbpsChanged: {
        if (qualityTierId !== "" && videoBitrateKbps !== qualityAppliedKbps)
            qualityTierId = ""
        Qt.callLater(settleSuggestion)
    }
    property string videoCodecId: "h264"
    property string rateControl: "crf"
    property int crf: 18
    property string videoPreset: "medium"
    // Dafin: "sdr" | "hdr10" | "hlg"; only sent for codecs with supportsHdr.
    property string colorProfile: "sdr"
    property string audioCodecId: "aac"
    property int audioBitrateKbps: 192
    property bool advancedOpen: false
    property bool exportWorkAreaOnly: false

    // Export frame rate. fpsNum 0 means "follow the project fps". Rational so the
    // NTSC rates (30000/1001 and friends) survive the round-trip.
    property string frameRateId: "project"
    property int fpsNum: 0
    property int fpsDen: 1
    property var frameRateOptions: []
    readonly property bool frameRateCustom: frameRateId === "custom"

    // Bitrate combo: preset kbps values, or "custom"
    property string audioBitrateChoice: "192"
    readonly property var audioBitratePresets: [64, 96, 128, 160, 192, 256, 320]
    readonly property var audioBitrateModel: [
        { label: qsTr("64 kbps"), value: "64" },
        { label: qsTr("96 kbps"), value: "96" },
        { label: qsTr("128 kbps"), value: "128" },
        { label: qsTr("160 kbps"), value: "160" },
        { label: qsTr("192 kbps"), value: "192" },
        { label: qsTr("256 kbps"), value: "256" },
        { label: qsTr("320 kbps"), value: "320" },
        { label: qsTr("Custom"), value: "custom" }
    ]

    // ---- Match my files / Recommended (ExportDialogSuggestSection) -----------------------------
    // Settings worked out from the files on the timeline (ExportSuggest.js). The ticked one fills in
    // the size, frame rate and bitrates; the format and the codecs stay as chosen.
    property string suggestionId: ""   // "" | "match" | "recommended"
    property bool suggestLoading: false
    property var suggestFiles: []
    property var suggestApplied: null  // the plan the settings hold while one is ticked
    property var suggestBefore: null   // the settings from before, for unticking
    readonly property var suggestProject: {
        var sz = projectSize()
        return { width: sz.width, height: sz.height, fps: EditorState.projectFile.projectFps() }
    }
    readonly property var suggestMatch: Suggest.plan("match", suggestFiles, suggestProject, videoCodecId)
    readonly property var suggestRecommended: Suggest.plan("recommended", suggestFiles, suggestProject, videoCodecId)

    function writeSuggestion(plan) {
        suggestApplied = plan
        socialId = ""
        qualityTierId = ""
        if (plan.picture) {
            targetHeight = plan.targetHeight
            scaleId = resolutionIdForHeight(targetHeight)
            if (scaleId === "custom")
                customHeight = targetHeight
            fpsNum = plan.fpsNum
            fpsDen = plan.fpsDen
            frameRateId = frameRateIdFor(fpsNum, fpsDen)
            videoBitrateKbps = plan.videoKbps
            if (videoSupportsBitrate && !videoLossless)
                rateControl = "bitrate"
        }
        if (plan.sound) {
            audioBitrateKbps = plan.audioKbps
            syncAudioBitrateChoice()
        }
        syncComboIndices()
    }

    // Ticks one ("" unticks and puts the earlier settings back).
    function applySuggestion(id) {
        if (id === "") {
            var b = suggestBefore
            suggestionId = ""
            suggestApplied = null
            suggestBefore = null
            if (!b)
                return
            targetHeight = b.targetHeight
            scaleId = b.scaleId
            customHeight = b.customHeight
            fpsNum = b.fpsNum
            fpsDen = b.fpsDen
            frameRateId = b.frameRateId
            videoBitrateKbps = b.videoBitrateKbps
            qualityAppliedKbps = b.videoBitrateKbps
            qualityTierId = b.qualityTierId
            rateControl = b.rateControl
            audioBitrateKbps = b.audioBitrateKbps
            syncAudioBitrateChoice()
            refreshCodecMeta()
            syncComboIndices()
            return
        }
        if (suggestionId === "")
            suggestBefore = { targetHeight: targetHeight, scaleId: scaleId, customHeight: customHeight,
                              fpsNum: fpsNum, fpsDen: fpsDen, frameRateId: frameRateId,
                              videoBitrateKbps: videoBitrateKbps, qualityTierId: qualityTierId,
                              rateControl: rateControl, audioBitrateKbps: audioBitrateKbps }
        suggestionId = id
        writeSuggestion(id === "match" ? suggestMatch : suggestRecommended)
    }

    // Runs once things have settled after any change. A setting changed by hand lets go of the ticked
    // choice and keeps what was typed; a codec change that moves the plan is followed.
    function settleSuggestion() {
        if (suggestionId === "" || !suggestApplied)
            return
        var a = suggestApplied
        var takesBitrate = videoSupportsBitrate && !videoLossless
        var changed = (a.picture && (targetHeight !== a.targetHeight || fpsNum !== a.fpsNum || fpsDen !== a.fpsDen
                                     || videoBitrateKbps !== a.videoKbps || qualityTierId !== ""
                                     || (takesBitrate && rateControl !== "bitrate")))
                || (a.sound && audioBitrateKbps !== a.audioKbps)
        if (changed) {
            suggestionId = ""
            suggestApplied = null
            suggestBefore = null
            return
        }
        var plan = suggestionId === "match" ? suggestMatch : suggestRecommended
        if (!Suggest.samePlan(plan, a))
            writeSuggestion(plan)
    }
    onTargetHeightChanged: Qt.callLater(settleSuggestion)
    onFpsNumChanged: Qt.callLater(settleSuggestion)
    onFpsDenChanged: Qt.callLater(settleSuggestion)
    onRateControlChanged: Qt.callLater(settleSuggestion)
    onAudioBitrateKbpsChanged: Qt.callLater(settleSuggestion)
    onQualityTierIdChanged: Qt.callLater(settleSuggestion)
    onSuggestMatchChanged: Qt.callLater(settleSuggestion)
    onSuggestRecommendedChanged: Qt.callLater(settleSuggestion)

    Connections {
        target: EditorState
        function onExportFileSpecsReady(files) {
            root.suggestFiles = files
            root.suggestLoading = false
            Qt.callLater(root.syncComboIndices) // the size list was rebuilt
        }
    }

    // The project's own size, from the "same as project" scale entry.
    function projectSize() {
        for (var i = 0; i < scaleOptions.length; ++i) {
            if (scaleOptions[i].targetHeight === 0)
                return { width: scaleOptions[i].width, height: scaleOptions[i].height }
        }
        return scaleOptions.length > 0
                ? { width: scaleOptions[0].width, height: scaleOptions[0].height }
                : { width: 0, height: 0 }
    }

    // ---- Resolution drop-down ------------------------------------------------------------------
    // "source", "s1080", "s2160"... or "custom". The export keeps the project's picture shape, so
    // a size is sent as a height and the width follows (Fmt.sizeForHeight mirrors the engine).
    property int customHeight: 1080
    readonly property var resolutionModel: {
        var sz = projectSize()
        var files = suggestMatch.picture ? Math.min(suggestMatch.width, suggestMatch.height) : 0
        return Fmt.resolutionRows(sz.width, sz.height, function (t) { return qsTr(t) }, files)
    }
    readonly property var exportSize: {
        var sz = projectSize()
        return Fmt.sizeForHeight(sz.width, sz.height, targetHeight)
    }
    function applyResolution(id) {
        socialId = ""
        if (id === "custom") {
            scaleId = "custom"
            var sz = projectSize()
            if (!(customHeight > 0))
                customHeight = sz.height > 0 ? sz.height : 1080
            targetHeight = customHeight
            return
        }
        for (var i = 0; i < resolutionModel.length; ++i) {
            if (resolutionModel[i].id === id) {
                scaleId = id
                targetHeight = resolutionModel[i].targetHeight
                return
            }
        }
    }
    function setCustomHeight(h) {
        customHeight = Math.max(16, Math.min(8640, Math.round(h / 2) * 2))
        scaleId = "custom"
        targetHeight = customHeight
    }
    // Picks the drop-down row for a height that came from saved settings or a preset.
    function resolutionIdForHeight(h) {
        for (var i = 0; i < resolutionModel.length; ++i)
            if (resolutionModel[i].id !== "custom" && resolutionModel[i].targetHeight === h)
                return resolutionModel[i].id
        return "custom"
    }

    // ---- 360° / 180° / VR ----------------------------------------------------------------------
    // Tags only: the frames are exported as they are (equirectangular, eyes stacked or side by
    // side), and the file says so, so YouTube, players and headsets show it as a sphere.
    property string projection: "flat"     // "flat" | "360" | "180"
    property string stereoMode: "mono"     // "mono" | "top-bottom" | "side-by-side"
    readonly property bool spatialOn: projection !== "flat" || stereoMode !== "mono"
    readonly property bool formatKeepsSpatial: !!(currentFormat && currentFormat.spatial)

    // ---- Platform specific tab -----------------------------------------------------------------
    property string platformId: ""        // a capped platform (WhatsApp, Discord, email...)
    property string platformVariantId: ""
    property string socialId: ""          // YouTube / TikTok / Instagram
    readonly property var platformCurrent: Fmt.cappedById(platformId)
    readonly property var platformVariant: Fmt.variantById(platformCurrent, platformVariantId)
    readonly property var platformPlan: {
        if (!platformVariant)
            return ({ ok: false })
        var sz = projectSize()
        return Fmt.planForLimit(platformVariant, exportSeconds, sz.width, sz.height,
                                EditorState.projectFile.projectFps())
    }
    readonly property var socialCurrent: Fmt.socialById(socialId)
    // The settings the platform tab sends: MP4 with H.264 (on the GPU when it is on) and AAC,
    // the size, frame rate and bitrates from the plan.
    function applyPlatformPlan() {
        if (exportTab !== "platform")
            return
        applySuggestion("")
        if (formatId !== "mp4")
            applyFormat("mp4")
        // 8-bit H.264, which every app plays: on the GPU when GPU Acceleration is on.
        var gpu = gpuWanted ? bestGpuCodec("h264") : null
        var want = gpu ? gpu : codecById(formatVideoCodecs, "h264")
        if (want && want.id !== videoCodecId) {
            videoCodecId = want.id
            applyVideoCodecDefaults(want)
            refreshCodecMeta()
        }
        if (formatTakes("aac"))
            audioCodecId = "aac"
        projection = "flat"
        stereoMode = "mono"
        qualityTierId = ""
        if (platformCurrent && platformPlan.ok) {
            targetHeight = platformPlan.targetHeight
            scaleId = resolutionIdForHeight(targetHeight)
            if (scaleId === "custom")
                customHeight = targetHeight
            fpsNum = platformPlan.fps
            fpsDen = 1
            frameRateId = frameRateIdFor(fpsNum, fpsDen)
            videoBitrateKbps = platformPlan.videoKbps
            audioBitrateKbps = platformPlan.audioKbps
            syncAudioBitrateChoice()
            if (videoSupportsBitrate)
                rateControl = "bitrate"
        } else if (socialCurrent) {
            var sz = projectSize()
            var h = Fmt.heightForShortSide(sz.width, sz.height, socialCurrent.shortSide)
            if (sz.height > 0 && h >= sz.height)
                h = 0 // never upscale for a site
            targetHeight = h
            scaleId = resolutionIdForHeight(h)
            videoBitrateKbps = socialCurrent.videoBitrateKbps
            if (videoSupportsBitrate && !videoLossless)
                rateControl = "bitrate"
        }
        syncComboIndices()
    }
    function pickPlatform(id) {
        socialId = ""
        platformId = id
        var p = Fmt.cappedById(id)
        platformVariantId = p ? p.variants[0].id : ""
        applyPlatformPlan()
    }
    function pickPlatformVariant(id) {
        platformVariantId = id
        applyPlatformPlan()
    }
    function pickSocial(id) {
        platformId = ""
        platformVariantId = ""
        socialId = id
        applyPlatformPlan()
    }
    onExportSecondsChanged: if (exportTab === "platform" && platformId !== "") applyPlatformPlan()
    // True when the project's shape differs from what a social site expects.
    function socialAspectMismatch(preset) {
        var sz = projectSize()
        if (!preset || sz.width <= 0 || sz.height <= 0)
            return false
        var want = preset.aspectW / preset.aspectH
        var have = sz.width / sz.height
        return Math.abs(have - want) / want > 0.03
    }

    property var videoCodecs: []
    property var audioCodecs: []
    property var scaleOptions: []
    property var currentVideoCodec: ({})
    property var currentAudioCodec: ({})

    readonly property bool videoLossless: !!(currentVideoCodec && currentVideoCodec.lossless)
    readonly property bool videoHasAlpha: !!(currentVideoCodec && currentVideoCodec.hasAlpha)
    readonly property bool videoSupportsHdr: !!(currentVideoCodec && currentVideoCodec.supportsHdr)
    readonly property bool videoSupportsCrf: !!(currentVideoCodec && currentVideoCodec.supportsCrf)
    readonly property bool videoSupportsBitrate: !!(currentVideoCodec && currentVideoCodec.supportsBitrate)
    readonly property bool videoSupportsPreset: !!(currentVideoCodec && currentVideoCodec.supportsPreset)
    readonly property var videoPresetList: (currentVideoCodec && currentVideoCodec.presets) ? currentVideoCodec.presets : []
    readonly property bool audioLossless: !!(currentAudioCodec && currentAudioCodec.lossless)
    readonly property bool isAudioOnly: exportMode === "audio"
    readonly property bool isGifExport: exportMode === "gif"
    readonly property bool isVideoExport: exportMode === "video"

    // ---- Dafin: title, destination, size estimate, GPU switch (Filmora-style) ------------------
    // The title is the file name; the folder is chosen here instead of in a second window. Phones
    // keep the system save picker (the storage framework picks the place and the name there).
    property string exportTitle: ""
    property string exportFolder: ""
    readonly property bool pathPickerAvailable: Qt.platform.os !== "android" && Qt.platform.os !== "ios"
    readonly property string effectiveTitle: exportTitle.trim().length > 0
                                             ? exportTitle : EditorState.projectFile.projectName
    readonly property bool exportFolderOk: !pathPickerAvailable || EditorState.exportFolderWritable(exportFolder)
    // The file's container is the format picked in the drop-down (the muxer follows its suffix).
    readonly property string outputContainer: currentFormat ? currentFormat.id
            : isGifExport ? "gif"
            : isAudioOnly ? EditorState.exportPreferredAudioOnlyContainer(audioCodecId)
                          : EditorState.exportPreferredContainer(videoCodecId, audioCodecId)
    readonly property string outputSuffix: currentFormat ? currentFormat.suffix
            : EditorState.exportDefaultSuffix(outputContainer, isAudioOnly)
    // The file that would be written now; a taken name shows its " (1)".
    readonly property string exportTargetPath:
            EditorState.exportUniquePath(exportFolder, effectiveTitle, outputSuffix)

    readonly property real exportSeconds: exportWorkAreaOnly && EditorState.workAreaActive
            ? Math.max(0, EditorState.workAreaOutSeconds - EditorState.workAreaInSeconds)
            : EditorState.durationSeconds
    // Bits over time, from the bitrate in the dialog (a guess for quality-based encoding, which is
    // why the dialog says "estimated"). Zero when it can't be guessed: lossless video, GIF.
    readonly property real estimatedBytes: {
        if (isGifExport || exportSeconds <= 0)
            return 0
        if (isAudioOnly) {
            // Lossless audio is about CD-quality PCM (24-bit PCM half as much again).
            var kbps = audioLossless ? (audioCodecId === "pcm24" ? 2117 : 1411) : audioBitrateKbps
            return kbps * 1000 / 8 * exportSeconds * 1.02
        }
        if (videoLossless)
            return 0
        return Tiers.estimateBytes(videoBitrateKbps, audioBitrateKbps, exportSeconds)
    }

    function chooseExportFolder() {
        var url = FileDialogs.openDirectory(qsTr("Choose the export folder"),
                                            EditorState.exportFolderUrl(exportFolder))
        var path = EditorState.exportLocalPath(url)
        if (path !== "")
            exportFolder = path
    }

    // GPU Acceleration: the hardware encoder of the same format (H.264, H.265, AV1), best first.
    function codecFamily(id) {
        var m = /^(h264|h265|av1)(_|$)/.exec(id || "")
        return m ? m[1] : ""
    }
    function bestGpuCodec(family) {
        if (family === "")
            return null
        var order = ["nvenc", "amf", "qsv", "vaapi", "videotoolbox", "mediacodec"]
        for (var o = 0; o < order.length; ++o) {
            for (var i = 0; i < formatVideoCodecs.length; ++i) {
                var c = formatVideoCodecs[i]
                if (c.hardware && c.available && c.id === family + "_" + order[o])
                    return c
            }
        }
        return null
    }
    // GPU Acceleration starts as Settings › Performance says (on unless switched off there); the
    // switch in this window changes the current export only and is not remembered.
    property bool gpuWanted: true
    readonly property string videoFamily: codecFamily(videoCodecId)
    readonly property string softwareCodecId: videoFamily === "h264" ? "h264"
            : videoFamily === "h265" ? "h265" : videoFamily === "av1" ? "av1_svt" : ""
    readonly property var gpuCodec: bestGpuCodec(videoFamily)
    readonly property bool gpuActive: !!(currentVideoCodec && currentVideoCodec.hardware)
    // The switch is for the plain formats: a 10-bit or lossless pick has no GPU twin and stays put.
    readonly property bool gpuSwitchAvailable: gpuCodec !== null
            && (gpuActive || videoCodecId === softwareCodecId)
    function setGpuAcceleration(on) {
        var target = on ? gpuCodec : codecById(formatVideoCodecs, softwareCodecId)
        if (!target || !target.available || target.id === videoCodecId)
            return
        videoCodecId = target.id
        applyVideoCodecDefaults(target)
        refreshCodecMeta()
        syncComboIndices()
    }

    function codecById(list, id) {
        for (var i = 0; i < list.length; ++i) {
            if (list[i].id === id)
                return list[i]
        }
        return null
    }

    function firstAvailableId(list, preferred) {
        var pref = codecById(list, preferred)
        if (pref && pref.available)
            return preferred
        for (var i = 0; i < list.length; ++i) {
            if (list[i].available)
                return list[i].id
        }
        return preferred
    }

    // Catalog from the engine plus a Custom… escape hatch for rates not listed.
    readonly property var frameRateModel: {
        var list = []
        for (var i = 0; i < frameRateOptions.length; ++i)
            list.push(frameRateOptions[i])
        list.push({ id: "custom", label: qsTr("Custom…"), fpsNum: 0, fpsDen: 1 })
        return list
    }

    // Picks the catalog entry matching num/den, else "custom" for a hand-typed rate.
    function frameRateIdFor(num, den) {
        if (!(num > 0) || !(den > 0))
            return "project"
        for (var i = 0; i < frameRateOptions.length; ++i) {
            var o = frameRateOptions[i]
            if (o.fpsNum === num && o.fpsDen === den)
                return o.id
        }
        return "custom"
    }

    function applyFrameRateChoice(entry) {
        if (!entry)
            return
        frameRateId = entry.id
        if (entry.id === "custom") {
            // Keep whatever rate was showing; only fall back when following the project.
            if (!(fpsNum > 0)) {
                fpsNum = EditorState.projectFile.projectFps()
                fpsDen = 1
            }
        } else {
            fpsNum = entry.fpsNum
            fpsDen = entry.fpsDen
        }
    }

    function syncAudioBitrateChoice() {
        var s = String(audioBitrateKbps)
        for (var i = 0; i < audioBitratePresets.length; ++i) {
            if (audioBitratePresets[i] === audioBitrateKbps) {
                audioBitrateChoice = s
                return
            }
        }
        audioBitrateChoice = "custom"
    }

    function applyAudioBitrateChoice(choice) {
        audioBitrateChoice = choice
        if (choice !== "custom") {
            var n = parseInt(choice, 10)
            if (!isNaN(n))
                audioBitrateKbps = n
        }
    }

    function refreshCodecMeta() {
        currentVideoCodec = codecById(videoCodecs, videoCodecId) || {}
        currentAudioCodec = codecById(audioCodecs, audioCodecId) || {}
        if (videoLossless)
            rateControl = "crf"
        else if (!videoSupportsCrf && videoSupportsBitrate)
            rateControl = "bitrate"
        else if (videoSupportsCrf && rateControl !== "bitrate")
            rateControl = "crf"
    }

    function applyVideoCodecDefaults(codec) {
        if (!codec)
            return
        if (codec.defaultCrf !== undefined)
            crf = codec.defaultCrf
        if (codec.defaultPreset)
            videoPreset = codec.defaultPreset
        if (codec.lossless)
            rateControl = "crf"
        else if (!codec.supportsCrf && codec.supportsBitrate)
            rateControl = "bitrate"
        else if (codec.supportsBitrate && (qualityTierId !== "" || suggestionId !== ""))
            rateControl = "bitrate" // a chosen Quality level or file match is a bitrate: keep it
        else if (codec.supportsCrf)
            rateControl = "crf"
    }

    function formatWorkAreaTime(seconds) {
        const clamped = Math.max(0, seconds)
        const m = Math.floor(clamped / 60)
        const s = clamped - m * 60
        const whole = Math.floor(s)
        const frac = Math.floor((s - whole) * 100)
        return String(m).padStart(2, "0") + ":" + String(whole).padStart(2, "0") + "."
               + String(frac).padStart(2, "0")
    }

    // Switches the Format drop-down: keeps the codecs when the new format takes them, else picks
    // the format's own (software first; the GPU twin follows the GPU Acceleration wish).
    property bool gifFpsApplied: false
    function applyFormat(id) {
        var prevKind = formatKind
        var next = formatById(id)
        if (next && next.kind === "gif")
            applySuggestion("") // a GIF at 4K and the files' frame rate is never wanted
        formatId = id
        var f = currentFormat
        if (!f)
            return
        if (f.kind === "video") {
            if (!formatTakes(videoCodecId) && f.videoCodecs.length > 0) {
                videoCodecId = f.videoCodecs[0]
                applyVideoCodecDefaults(codecById(videoCodecs, videoCodecId))
            }
            if (!formatTakes(audioCodecId) && f.audioCodecs.length > 0)
                audioCodecId = f.audioCodecs[0]
            refreshCodecMeta()
            if (gpuSwitchAvailable && gpuActive !== gpuWanted)
                setGpuAcceleration(gpuWanted)
            // 360° / VR choices stay put; a format that cannot hold them simply does not get them
            // (buildSettings), and they come back on switching to MP4 / MKV / WebM.
        } else if (f.kind === "audio") {
            if (!formatTakes(audioCodecId) && f.audioCodecs.length > 0)
                audioCodecId = f.audioCodecs[0]
            refreshCodecMeta()
        } else if (f.kind === "gif") {
            applyGifDefaults()
        }
        // Leaving GIF gives back the project's frame rate if GIF had set its 15 fps.
        if (prevKind === "gif" && f.kind !== "gif" && gifFpsApplied) {
            fpsNum = 0
            fpsDen = 1
            frameRateId = "project"
        }
        if (f.kind !== "gif")
            gifFpsApplied = false
        syncAudioBitrateChoice()
        advancedOpen = false
        syncComboIndices()
    }

    function applyGifDefaults() {
        if (!(fpsNum > 0) || frameRateId === "project") {
            fpsNum = 15
            fpsDen = 1
            frameRateId = frameRateIdFor(15, 1)
            gifFpsApplied = true
        }
        if (EditorState.workAreaActive)
            exportWorkAreaOnly = true
    }

    function formatById(id) {
        for (var i = 0; i < formats.length; ++i)
            if (formats[i].id === id)
                return formats[i]
        return null
    }

    // Dafin: the window always opens on Local with a video format (MP4 unless the last export
    // used another video format), never on GIF or audio. openAudioOnly() opens on an audio format.
    function openDialog(startFormatKind) {
        qualityTierId = ""
        qualityStandardId = "auto"
        suggestionId = ""
        suggestApplied = null
        suggestBefore = null
        suggestFiles = []
        suggestLoading = true
        EditorState.requestExportFileSpecs()
        videoCodecs = EditorState.exportVideoCodecs()
        audioCodecs = EditorState.exportAudioCodecs()
        scaleOptions = EditorState.exportScaleOptions()
        frameRateOptions = EditorState.exportFrameRateOptions()
        formats = EditorState.exportFormats()
        gpuWanted = EditorState.preferences.preferHardwareExport
        exportTab = "local"
        platformId = ""
        platformVariantId = ""
        socialId = ""
        gifFpsApplied = false

        var defaults = EditorState.exportDefaultSettings()
        var remembered = EditorState.lastExportSettings()
        var hasRemembered = !!(remembered
                               && (remembered.scaleId || remembered.videoCodecId
                                   || remembered.audioCodecId || remembered.gifExport))
        var src = hasRemembered ? remembered : defaults

        // The format to open on: the remembered one when it is of the kind wanted, else MP4 / MP3.
        var wantKind = startFormatKind === "audio" ? "audio" : "video"
        var startFormat = wantKind === "audio" ? "mp3" : "mp4"
        var rememberedFormat = hasRemembered ? formatById(remembered.formatId || "") : null
        if (rememberedFormat && rememberedFormat.kind === wantKind && rememberedFormat.available)
            startFormat = rememberedFormat.id
        if (!formatById(startFormat) || !formatById(startFormat).available) {
            for (var fi = 0; fi < formats.length; ++fi) {
                if (formats[fi].kind === wantKind && formats[fi].available) {
                    startFormat = formats[fi].id
                    break
                }
            }
        }
        formatId = startFormat

        videoCodecId = firstAvailableId(videoCodecs, src.videoCodecId || defaults.videoCodecId || "h264")
        audioCodecId = firstAvailableId(audioCodecs, src.audioCodecId || defaults.audioCodecId || "aac")
        rateControl = src.rateControl || defaults.rateControl || "crf"
        crf = (src.crf !== undefined && src.crf !== null) ? src.crf : (defaults.crf || 18)
        if (videoCodecId === "h264")
            crf = Math.max(1, crf)
        videoBitrateKbps = src.videoBitrateKbps || defaults.videoBitrateKbps || 12000
        videoPreset = src.videoPreset || defaults.videoPreset || "medium"
        colorProfile = src.colorProfile || "sdr"
        audioBitrateKbps = src.audioBitrateKbps || defaults.audioBitrateKbps || 192

        // Older builds saved x264 CRF 0 with a prohibitively slow preset.
        // Some builds already clamped that value to 1, so migrate both legacy
        // combinations to the fast, usable default encoder and quality.
        if (hasRemembered && src.videoCodecId === "h264"
                && src.rateControl === "crf" && Number(src.crf) <= 1
                && (src.videoPreset === "veryslow" || src.videoPreset === "placebo")) {
            videoCodecId = firstAvailableId(videoCodecs, defaults.videoCodecId)
            applyVideoCodecDefaults(codecById(videoCodecs, videoCodecId))
        }

        // A GIF's 15 fps is not carried into the next video.
        var restoredNum = (src.fpsNum !== undefined && src.fpsNum !== null && !src.gifExport) ? src.fpsNum : 0
        var restoredDen = (src.fpsDen !== undefined && src.fpsDen !== null && !src.gifExport) ? src.fpsDen : 1
        if (!(restoredNum > 0) || !(restoredDen > 0)) {
            restoredNum = 0
            restoredDen = 1
        }
        fpsNum = restoredNum
        fpsDen = restoredDen
        frameRateId = frameRateIdFor(restoredNum, restoredDen)

        advancedOpen = false
        exportTitle = EditorState.projectFile.projectName
        exportFolder = EditorState.exportDestinationFolder()
        exportWorkAreaOnly = EditorState.workAreaActive
                && (remembered.exportWorkAreaOnly === true)

        var meta = EditorState.projectFile.projectMetadata || {}
        tagTitleField.text = meta.title || EditorState.projectFile.projectName || ""
        tagArtistField.text = meta.author || ""
        tagAlbumField.text = ""
        tagCommentField.text = meta.description || ""

        // Resolution: the remembered height (any of the drop-down's rows or a custom one).
        if (hasRemembered && src.targetHeight !== undefined && src.targetHeight !== null
                && !src.gifExport && !src.audioOnly) {
            targetHeight = Math.max(0, Number(src.targetHeight) || 0)
            scaleId = resolutionIdForHeight(targetHeight)
            if (scaleId === "custom")
                customHeight = targetHeight
        } else {
            targetHeight = 0
            scaleId = "source"
            if (!hasRemembered && scaleOptions.length > 0 && scaleOptions[0].videoBitrateKbps)
                videoBitrateKbps = scaleOptions[0].videoBitrateKbps
        }

        // 360° / VR tags are remembered with the rest (a 360 project is exported again and again).
        projection = (hasRemembered && (remembered.projection === "360" || remembered.projection === "180"))
                ? remembered.projection : "flat"
        stereoMode = (hasRemembered && (remembered.stereoMode === "top-bottom" || remembered.stereoMode === "side-by-side"))
                ? remembered.stereoMode : "mono"
        // A project marked as 360° / 180° / VR (projectMetadata.projection / .stereoMode, set by the
        // 360° editing work when it opens such a video) exports as one without asking.
        if (meta.projection === "360" || meta.projection === "180" || meta.projection === "flat")
            projection = meta.projection
        if (meta.stereoMode === "mono" || meta.stereoMode === "top-bottom" || meta.stereoMode === "side-by-side")
            stereoMode = meta.stereoMode

        // Codec catalog defaults only on a fresh dialog — otherwise they wipe the remembered CRF.
        if (!hasRemembered)
            applyVideoCodecDefaults(codecById(videoCodecs, videoCodecId))
        refreshCodecMeta()
        // Fits the codecs to the format and sets GPU Acceleration from Settings › Performance:
        // H.264 for the widest compatibility, on the GPU when it is on, on the processor when off.
        // A format chosen by hand in Advanced (H.265, AV1, ProRes, 10-bit...) is kept as it was.
        applyFormat(formatId)
        syncAudioBitrateChoice()
        syncComboIndices()
        open()
    }

    function openAudioOnly() {
        openDialog("audio")
    }

    function syncComboIndices() {
        if (frameRateCombo)
            frameRateCombo.currentIndex = Math.max(0, frameRateCombo.indexOfValue(frameRateId))
        if (formatCombo)
            formatCombo.currentIndex = Math.max(0, formatCombo.indexOfValue(formatId))
        if (resolutionCombo)
            resolutionCombo.currentIndex = Math.max(0, resolutionCombo.indexOfValue(scaleId))
        if (gifFrameRateCombo)
            gifFrameRateCombo.currentIndex = Math.max(0, gifFrameRateCombo.indexOfValue(frameRateId))
        if (videoCodecCombo)
            videoCodecCombo.currentIndex = Math.max(0, videoCodecCombo.indexOfValue(videoCodecId))
        if (audioCodecCombo)
            audioCodecCombo.currentIndex = Math.max(0, audioCodecCombo.indexOfValue(audioCodecId))
        if (audioOnlyCodecCombo)
            audioOnlyCodecCombo.currentIndex = Math.max(0, audioOnlyCodecCombo.indexOfValue(audioCodecId))
        if (audioBitrateCombo)
            audioBitrateCombo.currentIndex = Math.max(0, audioBitrateCombo.indexOfValue(audioBitrateChoice))
        if (audioOnlyBitrateCombo)
            audioOnlyBitrateCombo.currentIndex = Math.max(0, audioOnlyBitrateCombo.indexOfValue(audioBitrateChoice))
        if (videoSupportsPreset && videoPresetList.length > 0 && presetCombo) {
            var pi = videoPresetList.indexOf(videoPreset)
            presetCombo.currentIndex = pi >= 0 ? pi : Math.max(0, videoPresetList.indexOf(
                                                                   currentVideoCodec.defaultPreset || ""))
            if (presetCombo.currentIndex >= 0 && presetCombo.currentIndex < videoPresetList.length)
                videoPreset = videoPresetList[presetCombo.currentIndex]
        }
    }

    function buildSettings() {
        var s = {
            "scaleId": scaleId,
            "targetHeight": targetHeight,
            "fpsNum": isAudioOnly ? 0 : fpsNum,
            "fpsDen": isAudioOnly ? 1 : fpsDen,
            "videoCodecId": videoCodecId,
            "rateControl": videoLossless ? "crf" : rateControl,
            "crf": crf,
            "videoBitrateKbps": videoBitrateKbps,
            "videoPreset": videoPreset,
            "colorProfile": videoSupportsHdr && !isAudioOnly && !isGifExport ? colorProfile : "sdr",
            "audioCodecId": audioCodecId,
            "audioBitrateKbps": audioBitrateKbps,
            "audioOnly": isAudioOnly,
            "gifExport": isGifExport,
            "exportWorkAreaOnly": exportWorkAreaOnly && EditorState.workAreaActive,
            "gpuAcceleration": gpuActive,
            "formatId": formatId,
            "projection": isVideoExport && formatKeepsSpatial ? projection : "flat",
            "stereoMode": isVideoExport && formatKeepsSpatial ? stereoMode : "mono"
        }
        // A size-capped platform: the finished export warns when it still came out too big.
        if (exportTab === "platform" && platformVariant) {
            s.sizeLimitBytes = Math.round(platformVariant.capMB * 1000 * 1000)
            s.sizeLimitName = platformCurrent.label
        }
        if (s.exportWorkAreaOnly) {
            s.startUs = Math.round(EditorState.workAreaInSeconds * 1000000)
            s.endUs = Math.round(EditorState.workAreaOutSeconds * 1000000)
        }
        if (isAudioOnly) {
            if (tagTitleField.text.length)
                s.metadataTitle = tagTitleField.text
            if (tagArtistField.text.length)
                s.metadataArtist = tagArtistField.text
            if (tagAlbumField.text.length)
                s.metadataAlbum = tagAlbumField.text
            if (tagCommentField.text.length)
                s.metadataComment = tagCommentField.text
        }
        return s
    }

    onAccepted: {
        if (pathPickerAvailable) {
            if (!exportFolderOk) {
                Toasts.info(qsTr("Pick a folder Dafin can save into."))
                open()
                return
            }
            EditorState.exportWithSettings(
                        EditorState.exportUniqueUrl(exportFolder, effectiveTitle, outputSuffix),
                        buildSettings())
            Toasts.info(qsTr("Export started…"))
            return
        }
        var filters = EditorState.exportSaveFilters(outputContainer, isAudioOnly)
        var dialogTitle = isGifExport ? qsTr("Export GIF")
                : isAudioOnly ? qsTr("Export Audio") : qsTr("Export Video")
        // SAF offers no overwrite, so a repeated default name would only ever pick up " (1)".
        var suggestedName = Qt.platform.os === "android"
                ? effectiveTitle + " " + Qt.formatDateTime(new Date(), "yyyyMMdd_HHmmss")
                : effectiveTitle
        var url = FileDialogs.saveFile(dialogTitle, filters,
                                       suggestedName, outputSuffix,
                                       EditorState.lastExportFolder())
        if (url != "") {
            EditorState.exportWithSettings(url, buildSettings())
            Toasts.info(qsTr("Export started…"))
        } else {
            Toasts.info(qsTr("Export cancelled."))
        }
    }

    // Dafin: "Add to queue" renders these settings in the background (ExportQueue) from a copy of
    // the project taken now, so editing can go on and more exports can be lined up behind it.
    footerExtra: [
        ExportDialogSummary { dialog: root },
        ThemedButton {
            visible: Qt.platform.os !== "android" && Qt.platform.os !== "ios"
            text: qsTr("Add to queue")
            glyph: Theme.icons.listVideo
            variant: "secondary"
            tooltip: qsTr("Render in the background while you keep editing")
            onClicked: root.addToQueue()
        }
    ]

    function addToQueue() {
        var url
        if (pathPickerAvailable) {
            if (!exportFolderOk) {
                Toasts.info(qsTr("Pick a folder Dafin can save into."))
                return
            }
            url = EditorState.exportUniqueUrl(exportFolder, effectiveTitle, outputSuffix)
        } else {
            url = FileDialogs.saveFile(qsTr("Add to export queue"),
                                       EditorState.exportSaveFilters(outputContainer, isAudioOnly),
                                       effectiveTitle, outputSuffix,
                                       EditorState.lastExportFolder())
        }
        if (url == "")
            return
        ExportQueue.addFromEditor(url, buildSettings())
        root.close()
    }

    // With Advanced open this content is ~800px tall against a 560px minimum
    // window height, so it has to scroll: unscrolled, the dialog overflowed the
    // window and took the Export/Cancel buttons off-screen with it.
    contentItem: Flickable {
        id: contentFlick
        width: parent ? parent.width : Theme.dialogWidthLg
        implicitHeight: Math.min(exportColumn.height, root.availableContentHeight)
        contentWidth: width
        contentHeight: exportColumn.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        // Bumped by ThemedSlider while a handle is dragged, so the dialog
        // doesn't steal the drag.
        property int dragLocks: 0
        interactive: contentHeight > height && dragLocks === 0
        ScrollBar.vertical: AppScrollBar {
            policy: contentFlick.contentHeight > contentFlick.height
                    ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
        }

        Column {
            id: exportColumn
            spacing: Theme.spacingXl
            width: contentFlick.width

            ExportDialogModeBar { dialog: root }

            ExportDialogDestination { dialog: root }

            ExportDialogWorkAreaCheck { dialog: root }

            // Settings worked out from the files: match the best of them, or the recommended ones.
            ExportDialogSuggestSection { dialog: root }

            // Local: Format · Resolution · Frame rate · Quality in a Filmora-like grid.
            ExportDialogFormatGrid {
                id: formatGrid
                dialog: root
            }

            ExportDialogPlatformSection {
                dialog: root
            }

            ExportDialogVideoSection {
                id: videoSection
                dialog: root
            }

            ExportDialogGifSection {
                id: gifSection
                dialog: root
            }

            ExportDialogAudioSection {
                id: audioSection
                dialog: root
            }
        }
    }
}
