.pragma library

// Dafin: the Export dialog's resolution list, the size-capped platforms (Platform specific tab)
// and the planner that fits an export under a platform's limit.
//
// The export keeps the project's picture shape: only the height is sent (ExportSettings::
// targetHeight) and the width follows, exactly as Exporter's scaleSize() works it out, so the
// sizes shown here are the sizes written.

// ---- resolutions -----------------------------------------------------------------------------

// Standard sizes by their shorter side (a 1080×1920 vertical video is "Full HD" too).
var STANDARD_SIZES = [
    { shortSide: 360,  name: "nHD · 360p" },
    { shortSide: 480,  name: "SD · 480p" },
    { shortSide: 720,  name: "HD · 720p" },
    { shortSide: 1080, name: "Full HD · 1080p" },
    { shortSide: 1440, name: "2K QHD · 1440p" },
    { shortSide: 2160, name: "4K UHD · 2160p" },
    { shortSide: 4320, name: "8K UHD · 4320p" }
]

function evenDown(v) {
    v = Math.floor(v)
    v -= v % 2
    return Math.max(2, v)
}

// Mirror of Exporter.cpp scaleSize(): height as asked (0 = project), width from the shape.
function sizeForHeight(projW, projH, targetH) {
    if (!(projW > 0) || !(projH > 0))
        return { width: 0, height: 0 }
    var h = targetH > 0 ? targetH : projH
    var w = Math.round(projW * h / projH)
    return { width: evenDown(w), height: evenDown(h) }
}

// The height to send so the shorter side of the export is `shortSide`.
function heightForShortSide(projW, projH, shortSide) {
    if (!(projW > 0) || !(projH > 0))
        return shortSide
    if (projH <= projW)
        return evenDown(shortSide)
    // Portrait: round the height up to even, so the width comes out at the full short side
    // (480 → 480×854, not 478×852).
    var h = Math.ceil(shortSide * projH / projW)
    return h % 2 ? h + 1 : h
}

function standardName(shortSide) {
    for (var i = 0; i < STANDARD_SIZES.length; ++i)
        if (STANDARD_SIZES[i].shortSide === shortSide)
            return STANDARD_SIZES[i].name
    return ""
}

// Rows for the Resolution drop-down: "Same as project", the standard sizes (larger ones marked
// as upscaled, unless the timeline has files that large: filesShort is their shorter side), then "Custom…". Each row: id, label, targetHeight, width, height.
function resolutionRows(projW, projH, qsTr, filesShort) {
    var rows = []
    var own = sizeForHeight(projW, projH, 0)
    var projShort = Math.min(own.width, own.height)
    var ownName = standardName(projShort)
    rows.push({ id: "source", targetHeight: 0, width: own.width, height: own.height,
                label: qsTr("%1×%2 (same as project%3)").arg(own.width).arg(own.height)
                           .arg(ownName.length ? " · " + ownName : "") })
    for (var i = 0; i < STANDARD_SIZES.length; ++i) {
        var st = STANDARD_SIZES[i]
        if (st.shortSide === projShort)
            continue
        var h = heightForShortSide(projW, projH, st.shortSide)
        var sz = sizeForHeight(projW, projH, h)
        var up = st.shortSide > Math.max(projShort, filesShort || 0)
        rows.push({ id: "s" + st.shortSide, targetHeight: h, width: sz.width, height: sz.height,
                    label: qsTr("%1×%2 (%3)").arg(sz.width).arg(sz.height)
                               .arg(up ? qsTr("%1, upscaled").arg(st.name) : st.name) })
    }
    rows.push({ id: "custom", targetHeight: -1, width: 0, height: 0, label: qsTr("Custom…") })
    return rows
}

// ---- size-capped platforms -------------------------------------------------------------------
//
// capMB is the platform's published limit; targetMB is what Dafin aims for, under it:
//  - chat apps: 92 % of the cap (single-pass encoders overshoot a little, the container adds some),
//  - email: the limit counts the whole message and attachments grow by about a third when they
//    are encoded into it (base64), so the file has to be about 1/1.37 of the cap.
// maxShort is the largest shorter side worth sending (the app recompresses anything bigger).
// Checked December 2026: WhatsApp Help Center (100 MB / 720p on a fast connection, 64 MB / 480p
// on a slow one), Discord's attachments FAQ (free 20 MB since August 2026, was 10 MB; Nitro Basic
// 50 MB, Nitro 500 MB), Messenger (25 MB; 100 MB for files since April 2025), Gmail and Yahoo Mail
// (25 MB per message), iCloud Mail (20 MB per message, Mail Drop up to 5 GB).
var CAPPED_PLATFORMS = [
    {
        id: "whatsapp", label: "WhatsApp",
        note: "Sending it as a Document instead skips WhatsApp's own compression (up to 2 GB).",
        variants: [
            { id: "fast", label: "Fast connection · 100 MB · 720p", capMB: 100, targetMB: 92, maxShort: 720 },
            { id: "slow", label: "Slow connection · 64 MB · 480p", capMB: 64, targetMB: 58, maxShort: 480 },
            { id: "old", label: "Older phones · 16 MB", capMB: 16, targetMB: 14.5, maxShort: 720 }
        ]
    },
    {
        id: "discord", label: "Discord",
        note: "Discord raised the free limit from 10 MB to 20 MB in August 2026. Pick 10 MB if the file is rejected.",
        variants: [
            { id: "free", label: "Free · 20 MB", capMB: 20, targetMB: 18.4, maxShort: 1080 },
            { id: "free10", label: "Free (old limit) · 10 MB", capMB: 10, targetMB: 9.2, maxShort: 720 },
            { id: "basic", label: "Nitro Basic · 50 MB", capMB: 50, targetMB: 46, maxShort: 1080 },
            { id: "nitro", label: "Nitro · 500 MB", capMB: 500, targetMB: 460, maxShort: 1080 }
        ]
    },
    {
        id: "messenger", label: "Facebook Messenger",
        note: "Messenger shrinks videos sent as media. Newer apps also take files up to 100 MB.",
        variants: [
            { id: "media", label: "Video · 25 MB", capMB: 25, targetMB: 23, maxShort: 720 },
            { id: "file", label: "File attachment · 100 MB", capMB: 100, targetMB: 92, maxShort: 1080 }
        ]
    },
    {
        id: "gmail", label: "Gmail & Yahoo Mail",
        note: "25 MB per email, counted after the attachment is encoded (about a third bigger), so Dafin aims for 18 MB. Bigger files become a Google Drive link in Gmail.",
        variants: [
            { id: "attach", label: "Attachment · 25 MB", capMB: 25, targetMB: 18, maxShort: 1080 }
        ]
    },
    {
        id: "applemail", label: "Apple Mail (iCloud)",
        note: "20 MB per email, counted after encoding, so Dafin aims for 14 MB. With Mail Drop turned on, Apple Mail sends up to 5 GB as a link.",
        variants: [
            { id: "attach", label: "Attachment · 20 MB", capMB: 20, targetMB: 14, maxShort: 1080 },
            { id: "maildrop", label: "Mail Drop · 5 GB", capMB: 5000, targetMB: 4600, maxShort: 2160 }
        ]
    }
]

// Uncapped sites: a size and a bitrate, as the old platform chips did.
var SOCIAL_PLATFORMS = [
    { id: "youtube", label: "YouTube", aspectW: 16, aspectH: 9, shortSide: 1080, videoBitrateKbps: 12000 },
    { id: "tiktok", label: "TikTok", aspectW: 9, aspectH: 16, shortSide: 1080, videoBitrateKbps: 8000 },
    { id: "instagram", label: "Instagram", aspectW: 9, aspectH: 16, shortSide: 1080, videoBitrateKbps: 8000 }
]

function cappedById(id) {
    for (var i = 0; i < CAPPED_PLATFORMS.length; ++i)
        if (CAPPED_PLATFORMS[i].id === id)
            return CAPPED_PLATFORMS[i]
    return null
}

function socialById(id) {
    for (var i = 0; i < SOCIAL_PLATFORMS.length; ++i)
        if (SOCIAL_PLATFORMS[i].id === id)
            return SOCIAL_PLATFORMS[i]
    return null
}

function variantById(platform, id) {
    if (!platform)
        return null
    for (var i = 0; i < platform.variants.length; ++i)
        if (platform.variants[i].id === id)
            return platform.variants[i]
    return platform.variants[0]
}

// H.264 at 30 fps: the least a size needs to look acceptable, and the most worth spending on it.
var LADDER = [
    { shortSide: 1080, minKbps: 2500, maxKbps: 8000 },
    { shortSide: 720,  minKbps: 1200, maxKbps: 5000 },
    { shortSide: 480,  minKbps: 600,  maxKbps: 2500 },
    { shortSide: 360,  minKbps: 350,  maxKbps: 1500 },
    { shortSide: 240,  minKbps: 150,  maxKbps: 800 }
]

// Fits an export of `seconds` into the variant's target. Returns
// { ok, tooLong, shortSide, targetHeight, width, height, fps, videoKbps, audioKbps, estimatedBytes }.
// tooLong: even 240p would be under its minimum, so the result will look poor (or run over).
function planForLimit(variant, seconds, projW, projH, projFps) {
    var out = { ok: false, tooLong: false }
    if (!variant || !(seconds > 0) || !(projW > 0) || !(projH > 0))
        return out
    var targetBytes = variant.targetMB * 1000 * 1000
    var fps = Math.min(projFps > 0 ? projFps : 30, 30)
    // 3 % for the container; the rest is shared between picture and sound.
    var totalKbps = targetBytes * 8 / seconds / 1000 * 0.97
    var audioKbps = variant.capMB <= 25 ? 96 : 128
    if (totalKbps < 400)
        audioKbps = 64
    var videoKbps = Math.floor(totalKbps - audioKbps)

    var projShort = Math.min(projW, projH)
    var limitShort = Math.min(variant.maxShort, projShort)
    var pick = null
    for (var i = 0; i < LADDER.length; ++i) {
        var step = LADDER[i]
        if (step.shortSide > limitShort)
            continue
        if (videoKbps >= step.minKbps) {
            pick = step
            break
        }
    }
    if (!pick) {
        pick = LADDER[LADDER.length - 1]
        out.tooLong = true
        // The smallest size still gets its floor; the export will be over and say so.
        videoKbps = Math.max(videoKbps, 100)
    }
    if (projShort < pick.shortSide)
        pick = { shortSide: projShort, minKbps: pick.minKbps, maxKbps: pick.maxKbps }
    videoKbps = Math.min(videoKbps, pick.maxKbps)

    var h = pick.shortSide >= projShort ? 0 : heightForShortSide(projW, projH, pick.shortSide)
    var sz = sizeForHeight(projW, projH, h)
    out.ok = true
    out.shortSide = pick.shortSide
    out.targetHeight = h
    out.width = sz.width
    out.height = sz.height
    out.fps = fps
    out.videoKbps = Math.max(100, videoKbps)
    out.audioKbps = audioKbps
    out.estimatedBytes = (out.videoKbps + audioKbps) * 1000 / 8 * seconds * 1.03
    return out
}
