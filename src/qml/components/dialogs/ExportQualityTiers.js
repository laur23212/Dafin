.pragma library

// Export quality tiers. EDIT THE TABLE BELOW to change any number in the Quality dropdown.
//
// Every figure is in Mbps for H.264 at 24/30 fps. `min`/`max` is the range shown to the user,
// `target` is the bitrate the tier sets (Excessive has no max: "N+"). The exporter multiplies the
// target by the frame rate and codec factors further down, so only this one table needs tuning.
//
// `maxShortSide` is the largest short side (the smaller of width and height, so a vertical
// 1080x1920 counts as Full HD) that still belongs to the standard. Entries are in ascending order.
var STANDARDS = [
    { id: "3gp",  label: "3GP / mobile", sub: "up to 288p",  maxShortSide: 288,
      low:       { min: 0.10, max: 0.20, target: 0.15 },
      medium:    { min: 0.25, max: 0.40, target: 0.32 },
      high:      { min: 0.50, max: 0.80, target: 0.65 },
      excessive: { min: 1.00, max: 0,    target: 1.25 } },
    { id: "sd",   label: "SD 480p",      sub: "up to 576p",  maxShortSide: 576,
      low:       { min: 0.8,  max: 1.5,  target: 1.1 },
      medium:    { min: 1.5,  max: 2.5,  target: 2.0 },
      high:      { min: 3.0,  max: 5.0,  target: 4.0 },
      excessive: { min: 6.0,  max: 0,    target: 7.5 } },
    { id: "720p", label: "HD 720p",      sub: "up to 800p",  maxShortSide: 800,
      low:       { min: 1.5,  max: 3.0,  target: 2.2 },
      medium:    { min: 3.0,  max: 5.0,  target: 4.0 },
      high:      { min: 6.0,  max: 9.0,  target: 7.5 },
      excessive: { min: 12.0, max: 0,    target: 15.0 } },
    { id: "1080p", label: "Full HD 1080p", sub: "up to 1200p", maxShortSide: 1200,
      low:       { min: 2.0,  max: 4.0,  target: 3.0 },
      medium:    { min: 5.0,  max: 8.0,  target: 6.5 },
      high:      { min: 10.0, max: 15.0, target: 12.0 },
      excessive: { min: 20.0, max: 0,    target: 25.0 } },
    { id: "2k",   label: "2K / 1440p",   sub: "up to 1600p", maxShortSide: 1600,
      low:       { min: 4.0,  max: 7.0,  target: 5.5 },
      medium:    { min: 8.0,  max: 14.0, target: 11.0 },
      high:      { min: 16.0, max: 24.0, target: 20.0 },
      excessive: { min: 32.0, max: 0,    target: 40.0 } },
    { id: "4k",   label: "4K / 2160p",   sub: "up to 2400p", maxShortSide: 2400,
      low:       { min: 8.0,  max: 14.0, target: 11.0 },
      medium:    { min: 16.0, max: 25.0, target: 20.0 },
      high:      { min: 35.0, max: 45.0, target: 40.0 },
      excessive: { min: 60.0, max: 0,    target: 75.0 } },
    { id: "8k",   label: "8K / 4320p",   sub: "above 2400p", maxShortSide: 1000000,
      low:       { min: 30.0, max: 45.0, target: 38.0 },
      medium:    { min: 50.0, max: 80.0, target: 65.0 },
      high:      { min: 100.0, max: 140.0, target: 120.0 },
      excessive: { min: 180.0, max: 0,   target: 220.0 } }
]

// Text for each tier. `pros` / `cons` are shown under the dropdown.
var TIERS = [
    { id: "low", label: "Low",
      summary: "Heavy compression: blockiness or banding is visible in fast scenes. Basic streaming.",
      pros: "Smallest files, quick to upload and share.",
      cons: "Visible artifacts in motion, gradients and dark scenes; not for anything you will re-edit." },
    { id: "medium", label: "Medium",
      summary: "Standard web streaming (YouTube / Netflix level): a good balance of file size and clarity.",
      pros: "Looks good on phones and monitors, files stay manageable.",
      cons: "Fine grain and very fast action lose a little detail." },
    { id: "high", label: "High",
      summary: "Near-transparent quality: keeps fine detail and film grain and handles fast action.",
      pros: "Hard to tell from the original; safe for upload platforms that re-encode.",
      cons: "Files are 2 to 3 times bigger than Medium." },
    { id: "excessive", label: "Excessive",
      summary: "Diminishing returns. Only worth it for archival masters or heavy colour grading.",
      pros: "Maximum headroom for further editing and grading.",
      cons: "Very large files; the gain over High is rarely visible." },
    { id: "native", label: "Native (match the footage)",
      summary: "Uses the highest bitrate among the media on the timeline, so the export is never starved compared with the source.",
      pros: "Keeps as much of the source quality as the source had.",
      cons: "Can be huge, especially with camera or screen-capture footage." }
]

// Same visual quality needs fewer bits with a newer codec.
function codecFactor(codecId) {
    var id = String(codecId || "")
    if (id.indexOf("av1") === 0) return 0.5
    if (id.indexOf("h265") === 0 || id.indexOf("hevc") === 0) return 0.6
    if (id.indexOf("vp9") === 0) return 0.7
    return 1.0
}

function codecFamilyLabel(codecId) {
    var id = String(codecId || "")
    if (id.indexOf("av1") === 0) return "AV1"
    if (id.indexOf("h265") === 0 || id.indexOf("hevc") === 0) return "H.265 / HEVC"
    if (id.indexOf("vp9") === 0) return "VP9"
    return "H.264"
}

// 24/30 fps is 1.0x, 60 fps is 1.5x, in between is a straight line, and above 60 it keeps rising
// more slowly (120 fps is about 2.3x). Below 24 fps the need falls with the frame rate.
function fpsFactor(fps) {
    if (!(fps > 0)) return 1.0
    if (fps <= 30) return fps < 24 ? Math.max(0.6, fps / 24) : 1.0
    if (fps <= 60) return 1.0 + 0.5 * (fps - 30) / 30
    return 1.5 * Math.pow(fps / 60, 0.6)
}

function standardById(id) {
    for (var i = 0; i < STANDARDS.length; ++i)
        if (STANDARDS[i].id === id) return STANDARDS[i]
    return STANDARDS[3]
}

// Standard that matches an export size (width x height, either orientation).
function standardForSize(width, height) {
    var s = Math.min(width > 0 ? width : 1e9, height > 0 ? height : 1e9)
    if (s >= 1e9) return STANDARDS[3]
    for (var i = 0; i < STANDARDS.length; ++i)
        if (s <= STANDARDS[i].maxShortSide) return STANDARDS[i]
    return STANDARDS[STANDARDS.length - 1]
}

function round2(v) { return Math.round(v * 100) / 100 }

// A tier's numbers after the frame rate and codec factors, ready to show.
// nativeKbps is the highest source bitrate (0 when unknown). Returns null for an unknown tier.
function resolve(standard, tierId, codecId, fps, nativeKbps) {
    var f = fpsFactor(fps) * codecFactor(codecId)
    if (tierId === "native") {
        if (!(nativeKbps > 0)) return { id: "native", available: false, kbps: 0, minMbps: 0, maxMbps: 0, factor: 1 }
        return { id: "native", available: true, kbps: Math.round(nativeKbps),
                 minMbps: nativeKbps / 1000, maxMbps: nativeKbps / 1000, factor: 1 }
    }
    var t = standard[tierId]
    if (!t) return null
    return { id: tierId, available: true, kbps: Math.round(t.target * f * 1000),
             minMbps: round2(t.min * f), maxMbps: t.max > 0 ? round2(t.max * f) : 0, factor: f }
}

function rangeText(r) {
    if (!r || !r.available) return ""
    if (r.id === "native") return fmtMbps(r.kbps / 1000)
    if (r.maxMbps > 0) return fmtNum(r.minMbps) + "–" + fmtNum(r.maxMbps) + " Mbps"
    return fmtNum(r.minMbps) + "+ Mbps"
}

function fmtNum(v) { return v >= 10 ? String(Math.round(v * 10) / 10) : String(round2(v)) }
function fmtMbps(v) { return fmtNum(v) + " Mbps" }

function fmtBytes(b) {
    if (!(b > 0)) return "–"
    // MB from 1 to 999, GB from 1 GB on, up to two decimals ("1.23 GB", "2.5 GB", "12 GB").
    if (b >= 1e9 || Math.round(b / 1e6) >= 1000)
        return String(parseFloat((b / 1e9).toFixed(2))) + " GB"
    if (b >= 1e6) return Math.round(b / 1e6) + " MB"
    return Math.max(1, Math.round(b / 1e3)) + " KB"
}

// 00:14:12 (hours:minutes:seconds, always three groups, rounded to the whole second).
function fmtDuration(seconds) {
    var total = Math.max(0, Math.round(seconds || 0))
    var h = Math.floor(total / 3600)
    var m = Math.floor((total % 3600) / 60)
    var sec = total % 60
    function two(n) { return (n < 10 ? "0" : "") + n }
    return two(h) + ":" + two(m) + ":" + two(sec)
}

// Video + audio bits over the duration, plus 3 % container overhead.
function estimateBytes(videoKbps, audioKbps, seconds) {
    if (!(seconds > 0) || !(videoKbps > 0)) return 0
    return (videoKbps + Math.max(0, audioKbps)) * 1000 / 8 * seconds * 1.03
}

// True when a Native export would be unreasonably large: more than 1.5x the standard's Excessive
// floor (after the factors) or a file over 4 GB.
function nativeIsHuge(standard, kbps, seconds, audioKbps, codecId, fps) {
    var f = fpsFactor(fps) * codecFactor(codecId)
    if (kbps / 1000 > standard.excessive.min * f * 1.5) return true
    return estimateBytes(kbps, audioKbps, seconds) > 4e9
}
