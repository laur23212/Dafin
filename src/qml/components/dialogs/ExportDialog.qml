import QtQuick
import QtQuick.Controls.Basic
import Drift
import "ExportQualityTiers.js" as Tiers

ThemedDialog {
    id: root

    // Combo and tag fields live in the section components. These aliases keep
    // syncComboIndices() and buildSettings() addressing them by the same names.
    property alias frameRateCombo: videoSection.frameRateCombo
    property alias gifFrameRateCombo: gifSection.gifFrameRateCombo
    property alias videoCodecCombo: videoSection.videoCodecCombo
    property alias audioCodecCombo: videoSection.audioCodecCombo
    property alias audioBitrateCombo: videoSection.audioBitrateCombo
    property alias presetCombo: videoSection.presetCombo
    property alias audioOnlyCodecCombo: audioSection.audioOnlyCodecCombo
    property alias audioOnlyBitrateCombo: audioSection.audioOnlyBitrateCombo
    property alias tagTitleField: audioSection.tagTitleField
    property alias tagArtistField: audioSection.tagArtistField
    property alias tagAlbumField: audioSection.tagAlbumField
    property alias tagCommentField: audioSection.tagCommentField

    title: qsTr("Export")
    acceptText: qsTr("Export")
    preferredWidth: Theme.dialogWidthLg

    property string exportMode: "video" // "video" | "audio" | "gif"
    property string scaleId: "source"
    // Platform preset chip (YouTube, TikTok…). "" = none; every value stays editable afterwards.
    property string platformPresetId: ""
    property int targetHeight: 0
    property int videoBitrateKbps: 12000

    // Quality dropdown (ExportDialogQualitySection): "" = Custom, else low | medium | high |
    // excessive | native. qualityStandardId "auto" follows the export size. qualityAppliedKbps is
    // the bitrate the tier last set, so a hand-typed bitrate can be told apart and returns to Custom.
    property string qualityTierId: ""
    property string qualityStandardId: "auto"
    property int qualityAppliedKbps: 0
    onVideoBitrateKbpsChanged: {
        if (qualityTierId !== "" && videoBitrateKbps !== qualityAppliedKbps)
            qualityTierId = ""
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
    readonly property var audioBitratePresets: [96, 128, 160, 192, 256, 320]
    readonly property var audioBitrateModel: [
        { label: qsTr("96 kbps"), value: "96" },
        { label: qsTr("128 kbps"), value: "128" },
        { label: qsTr("160 kbps"), value: "160" },
        { label: qsTr("192 kbps"), value: "192" },
        { label: qsTr("256 kbps"), value: "256" },
        { label: qsTr("320 kbps"), value: "320" },
        { label: qsTr("Custom"), value: "custom" }
    ]

    // Resolution + bitrate + aspect only. Heights are for a landscape / portrait project (the
    // export keeps the project's picture shape, so only the height is set); bitrates are in kbps.
    readonly property var platformPresets: [
        { id: "youtube", label: qsTr("YouTube"), aspectW: 16, aspectH: 9, landscapeHeight: 1080, portraitHeight: 1920, videoBitrateKbps: 12000 },
        { id: "tiktok", label: qsTr("TikTok"), aspectW: 9, aspectH: 16, landscapeHeight: 1080, portraitHeight: 1920, videoBitrateKbps: 8000 },
        { id: "instagram", label: qsTr("Instagram"), aspectW: 9, aspectH: 16, landscapeHeight: 1080, portraitHeight: 1920, videoBitrateKbps: 8000 },
        { id: "whatsapp", label: qsTr("WhatsApp"), aspectW: 16, aspectH: 9, landscapeHeight: 720, portraitHeight: 1280, videoBitrateKbps: 2500 }
    ]
    readonly property var platformPresetCurrent: {
        for (var i = 0; i < platformPresets.length; ++i) {
            if (platformPresets[i].id === platformPresetId)
                return platformPresets[i]
        }
        return null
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

    // True when the project's shape differs from what the preset is made for.
    function platformAspectMismatch(preset) {
        var sz = projectSize()
        if (!preset || sz.width <= 0 || sz.height <= 0)
            return false
        var want = preset.aspectW / preset.aspectH
        var have = sz.width / sz.height
        return Math.abs(have - want) / want > 0.03
    }

    function applyPlatformPreset(preset) {
        if (!preset)
            return
        var sz = projectSize()
        var h = (sz.height > sz.width) ? preset.portraitHeight : preset.landscapeHeight
        if (sz.height > 0 && h > sz.height)
            h = sz.height // never upscale
        platformPresetId = preset.id
        scaleId = ""
        targetHeight = (sz.height > 0 && h === sz.height) ? 0 : h
        videoBitrateKbps = preset.videoBitrateKbps
        if (videoSupportsBitrate && !videoLossless)
            rateControl = "bitrate"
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

    // ---- Dafin: title, destination, size estimate, GPU switch (Filmora-style) ------------------
    // The title is the file name; the folder is chosen here instead of in a second window. Phones
    // keep the system save picker (the storage framework picks the place and the name there).
    property string exportTitle: ""
    property string exportFolder: ""
    readonly property bool pathPickerAvailable: Qt.platform.os !== "android" && Qt.platform.os !== "ios"
    readonly property string effectiveTitle: exportTitle.trim().length > 0
                                             ? exportTitle : EditorState.projectFile.projectName
    readonly property bool exportFolderOk: !pathPickerAvailable || EditorState.exportFolderWritable(exportFolder)
    readonly property string outputContainer: isGifExport ? "gif"
            : isAudioOnly ? EditorState.exportPreferredAudioOnlyContainer(audioCodecId)
                          : EditorState.exportPreferredContainer(videoCodecId, audioCodecId)
    readonly property string outputSuffix: EditorState.exportDefaultSuffix(outputContainer, isAudioOnly)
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
            // Lossless audio is about CD-quality PCM.
            var kbps = audioLossless ? 1411 : audioBitrateKbps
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
            for (var i = 0; i < videoCodecs.length; ++i) {
                var c = videoCodecs[i]
                if (c.hardware && c.available && c.id === family + "_" + order[o])
                    return c
            }
        }
        return null
    }
    readonly property string videoFamily: codecFamily(videoCodecId)
    readonly property string softwareCodecId: videoFamily === "h264" ? "h264"
            : videoFamily === "h265" ? "h265" : videoFamily === "av1" ? "av1_svt" : ""
    readonly property var gpuCodec: bestGpuCodec(videoFamily)
    readonly property bool gpuActive: !!(currentVideoCodec && currentVideoCodec.hardware)
    // The switch is for the plain formats: a 10-bit or lossless pick has no GPU twin and stays put.
    readonly property bool gpuSwitchAvailable: gpuCodec !== null
            && (gpuActive || videoCodecId === softwareCodecId)
    function setGpuAcceleration(on) {
        var target = on ? gpuCodec : codecById(videoCodecs, softwareCodecId)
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

    function applyGifDefaults() {
        if (!(fpsNum > 0) || frameRateId === "project") {
            fpsNum = 15
            fpsDen = 1
            frameRateId = frameRateIdFor(15, 1)
        }
        if (EditorState.workAreaActive)
            exportWorkAreaOnly = true
    }

    function openDialog() {
        qualityTierId = ""
        qualityStandardId = "auto"
        videoCodecs = EditorState.exportVideoCodecs()
        audioCodecs = EditorState.exportAudioCodecs()
        scaleOptions = EditorState.exportScaleOptions()
        frameRateOptions = EditorState.exportFrameRateOptions()

        var defaults = EditorState.exportDefaultSettings()
        var remembered = EditorState.lastExportSettings()
        var hasRemembered = !!(remembered
                               && (remembered.scaleId || remembered.videoCodecId
                                   || remembered.audioCodecId || remembered.gifExport))
        var src = hasRemembered ? remembered : defaults

        // Always open on Video unless the last export was audio-only or GIF.
        exportMode = hasRemembered && src.gifExport ? "gif"
                : hasRemembered && src.audioOnly ? "audio" : "video"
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
        syncAudioBitrateChoice()

        var restoredNum = (src.fpsNum !== undefined && src.fpsNum !== null) ? src.fpsNum : 0
        var restoredDen = (src.fpsDen !== undefined && src.fpsDen !== null) ? src.fpsDen : 1
        if (!(restoredNum > 0) || !(restoredDen > 0)) {
            restoredNum = 0
            restoredDen = 1
        }
        fpsNum = restoredNum
        fpsDen = restoredDen
        frameRateId = frameRateIdFor(restoredNum, restoredDen)
        if (exportMode === "gif")
            applyGifDefaults()

        platformPresetId = ""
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

        var restoredScale = false
        if (hasRemembered && src.scaleId && scaleOptions.length > 0) {
            for (var i = 0; i < scaleOptions.length; ++i) {
                if (scaleOptions[i].id === src.scaleId) {
                    scaleId = scaleOptions[i].id
                    targetHeight = scaleOptions[i].targetHeight
                    // Keep the remembered bitrate when Advanced was customized; otherwise use
                    // the chip's suggested bitrate for that scale.
                    if (src.videoBitrateKbps === undefined || src.videoBitrateKbps === null)
                        videoBitrateKbps = scaleOptions[i].videoBitrateKbps || videoBitrateKbps
                    restoredScale = true
                    break
                }
            }
        }
        if (!restoredScale) {
            if (scaleOptions.length > 0) {
                scaleId = scaleOptions[0].id
                targetHeight = scaleOptions[0].targetHeight
                if (!hasRemembered && scaleOptions[0].videoBitrateKbps)
                    videoBitrateKbps = scaleOptions[0].videoBitrateKbps
            } else {
                scaleId = "source"
                targetHeight = 0
            }
        }

        // Codec catalog defaults only on a fresh dialog — otherwise they wipe the remembered CRF.
        if (!hasRemembered)
            applyVideoCodecDefaults(codecById(videoCodecs, videoCodecId))
        refreshCodecMeta()
        syncComboIndices()
        // GPU Acceleration starts on whenever this computer has a GPU encoder for the format, unless
        // the last export switched it off in this dialog (older saved settings have no choice yet).
        // Dafin picks the encoder itself: H.264 for the widest compatibility, on the GPU when the
        // switch is on, on the processor when it is off. Only a format chosen by hand in Advanced
        // (H.265, AV1, ProRes, 10-bit...) is kept as it was.
        var gpuWasOff = hasRemembered && src.gpuAcceleration === false
        if (!isAudioOnly && !isGifExport && gpuSwitchAvailable) {
            if (gpuWasOff && gpuActive)
                setGpuAcceleration(false)
            else if (!gpuWasOff && !gpuActive)
                setGpuAcceleration(true)
        }
        open()
    }

    function openAudioOnly() {
        openDialog()
        exportMode = "audio"
        syncComboIndices()
    }

    function syncComboIndices() {
        if (frameRateCombo)
            frameRateCombo.currentIndex = Math.max(0, frameRateCombo.indexOfValue(frameRateId))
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
            "gpuAcceleration": gpuActive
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
