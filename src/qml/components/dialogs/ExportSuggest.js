.pragma library
.import "ExportFormats.js" as Fmt
.import "ExportQualityTiers.js" as Tiers

// Dafin: export settings worked out from the files on the timeline (EditorState.requestExportFileSpecs).
//
// "match": the highest size, frame rate, video bitrate and sound bitrate found among the files, each
// taken on its own. "recommended": their average, weighted by how long each file plays, turned into
// settings that make sense: a standard size, the frame rate used the longest, and no more video
// bitrate than the High quality level's top for that size. Neither ever goes above the files.

var AUDIO_STEPS = [64, 96, 128, 160, 192, 256, 320]
var MAX_AUDIO_KBPS = 320    // what uncompressed sound counts as
var MAX_VIDEO_KBPS = 100000 // the most the Export window takes
var FRAME_RATES = [[24000, 1001], [24, 1], [25, 1], [30000, 1001], [30, 1], [48, 1], [50, 1],
                   [60000, 1001], [60, 1], [120, 1], [240, 1]]

// The shorter side of the export at which a file of w x h still has a pixel for every pixel. A
// landscape file in a portrait project counts by its size class, so 4K stays 4K.
function shortSideFor(w, h, projW, projH) {
    var projShort = Math.min(projW, projH)
    var scale = Math.min(Math.max(w, h) / Math.max(projW, projH), Math.min(w, h) / projShort)
    var side = projShort * scale
    var known = [projShort]
    for (var i = 0; i < Fmt.STANDARD_SIZES.length; ++i)
        known.push(Fmt.STANDARD_SIZES[i].shortSide)
    for (var k = 0; k < known.length; ++k)
        if (Math.abs(side - known[k]) <= known[k] * 0.01) // 1920x1088 is 1080p
            return known[k]
    return Fmt.evenDown(side)
}

// A measured rate (29.87 from a phone) as the rate it stands for.
function frameRate(fps) {
    var best = null
    for (var i = 0; i < FRAME_RATES.length; ++i) {
        var value = FRAME_RATES[i][0] / FRAME_RATES[i][1]
        var off = Math.abs(fps - value) / value
        if (off <= 0.015 && (!best || off < best.off))
            best = { num: FRAME_RATES[i][0], den: FRAME_RATES[i][1], value: value, off: off }
    }
    if (best)
        return best
    var whole = Math.max(1, Math.min(240, Math.floor(fps)))
    return { num: whole, den: 1, value: whole, off: 0 }
}

// Slowed footage has fewer new frames a second, but a file is never asked for less than the
// project's rate because of it: titles and the other clips still move at that rate.
function usefulFps(file, projFps) {
    return Math.max(file.fps * (file.rate > 0 ? file.rate : 1), Math.min(file.fps, projFps))
}

// A variable-bitrate 192 kbps file measures 189 or 195.
function soundKbps(file) {
    if (file.audioLossless)
        return MAX_AUDIO_KBPS
    for (var i = 0; i < AUDIO_STEPS.length; ++i)
        if (Math.abs(file.audioKbps - AUDIO_STEPS[i]) <= AUDIO_STEPS[i] * 0.07)
            return AUDIO_STEPS[i]
    return Math.max(32, Math.min(MAX_AUDIO_KBPS, Math.round(file.audioKbps)))
}

function nearest(list, value) {
    var best = list[0]
    for (var i = 1; i < list.length; ++i)
        if (Math.abs(list[i] - value) <= Math.abs(best - value))
            best = list[i]
    return best
}

function roundDown(kbps) {
    return kbps >= 10000 ? Math.floor(kbps / 1000) * 1000 : kbps >= 1000 ? Math.floor(kbps / 100) * 100
                                                                         : Math.round(kbps)
}

// The entry with the highest value: { value, file }, or null.
function highest(files, valueOf) {
    var best = null
    for (var i = 0; i < files.length; ++i) {
        var v = valueOf(files[i])
        if (v > 0 && (!best || v > best.value))
            best = { value: v, file: files[i] }
    }
    return best
}

function average(files, valueOf, secondsOf) {
    var sum = 0, seconds = 0
    for (var i = 0; i < files.length; ++i) {
        var v = valueOf(files[i])
        if (!(v > 0))
            continue
        sum += v * secondsOf(files[i])
        seconds += secondsOf(files[i])
    }
    return seconds > 0 ? sum / seconds : 0
}

// files: the maps from the engine. project: { width, height, fps }. Returns
// { picture, targetHeight, width, height, fpsNum, fpsDen, fps, videoKbps, sound, audioKbps, and for
//   the explanation: sizeFrom, fpsFrom, videoFrom, audioFrom (file names), videoLimited, videoGuessed,
//   videoTrimmed, belowProject, losslessSound, fileCount }.
// picture / sound say whether the files give anything to go by; fpsNum 0 means the project's rate.
function plan(kind, files, project, codecId) {
    var out = { kind: kind, picture: false, sound: false, targetHeight: 0, width: 0, height: 0, fpsNum: 0,
                fpsDen: 1, fps: 0, videoKbps: 0, audioKbps: 0, sizeFrom: "", fpsFrom: "", videoFrom: "",
                audioFrom: "", videoLimited: false, videoGuessed: false, videoTrimmed: false,
                belowProject: false, losslessSound: false, fileCount: files ? files.length : 0 }
    if (!files || !(project.width > 0) || !(project.height > 0))
        return out
    var pictures = files.filter(function (f) { return f.pictureSeconds > 0 && f.width > 0 && f.height > 0 })
    var sounds = files.filter(function (f) { return f.soundSeconds > 0 && (f.audioLossless || f.audioKbps > 0) })
    var match = kind === "match"
    var playing = function (f) { return f.pictureSeconds }

    if (pictures.length > 0) {
        out.picture = true
        // size
        var sideOf = function (f) { return shortSideFor(f.width, f.height, project.width, project.height) }
        var top = highest(pictures, sideOf)
        var projShort = Math.min(project.width, project.height)
        var side = top.value
        if (!match) {
            var sizes = [top.value]
            if (projShort <= top.value)
                sizes.push(projShort)
            for (var i = 0; i < Fmt.STANDARD_SIZES.length; ++i)
                if (Fmt.STANDARD_SIZES[i].shortSide <= top.value)
                    sizes.push(Fmt.STANDARD_SIZES[i].shortSide)
            sizes.sort(function (a, b) { return a - b })
            side = nearest(sizes, average(pictures, sideOf, playing))
        }
        out.sizeFrom = top.file.name
        out.targetHeight = side === projShort ? 0
                         : Math.min(8640, Fmt.heightForShortSide(project.width, project.height, side))
        var size = Fmt.sizeForHeight(project.width, project.height, out.targetHeight)
        out.width = size.width
        out.height = size.height
        out.belowProject = side < projShort

        // frame rate
        var rateOf = function (f) { return f.fps > 0 ? frameRate(usefulFps(f, project.fps)).value : 0 }
        var rate = highest(pictures, rateOf)
        if (!match) {
            var seconds = {}
            pictures.forEach(function (f) {
                var r = rateOf(f)
                if (r > 0)
                    seconds[r] = (seconds[r] || 0) + f.pictureSeconds
            })
            rate = highest(pictures, function (f) { var r = rateOf(f); return r > 0 ? seconds[r] : 0 })
            if (rate)
                rate = { value: rateOf(rate.file), file: rate.file }
        }
        out.fps = project.fps
        if (rate) {
            out.fpsFrom = rate.file.name
            // 29.97 in a 30 fps project: follow the project.
            if (Math.abs(rate.value - project.fps) / project.fps > 0.002) {
                var r = frameRate(rate.value)
                out.fpsNum = r.num
                out.fpsDen = r.den
                out.fps = r.value
            }
        }

        // video bitrate
        var kbpsOf = function (f) { return f.videoKbps }
        var most = highest(pictures, kbpsOf)
        var high = Tiers.resolve(Tiers.standardForSize(out.width, out.height), "high", codecId, out.fps, 0)
        if (!most) {
            out.videoKbps = high.kbps
            out.videoGuessed = true
        } else if (match) {
            out.videoKbps = roundDown(Math.min(MAX_VIDEO_KBPS, most.value))
            out.videoLimited = most.value >= MAX_VIDEO_KBPS * 1.05
            out.videoFrom = most.file.name
        } else {
            var mean = average(pictures, kbpsOf, playing)
            var enough = high.maxMbps * 1000
            out.videoTrimmed = mean > enough
            out.videoKbps = roundDown(Math.min(mean, enough))
            out.videoFrom = most.file.name
        }
        out.videoKbps = Math.max(100, out.videoKbps)
    }

    if (sounds.length > 0) {
        out.sound = true
        var loud = highest(sounds, soundKbps)
        out.audioFrom = loud.file.name
        out.losslessSound = !!loud.file.audioLossless
        out.audioKbps = loud.value
        if (!match) {
            var steps = AUDIO_STEPS.filter(function (s) { return s < loud.value }).concat([loud.value])
            out.audioKbps = nearest(steps, average(sounds, soundKbps, function (f) { return f.soundSeconds }))
        }
    }
    return out
}

// Which files "match" took its numbers from: [{ file, what: ["size", "fps", "video", "sound"] }].
function sources(p) {
    var list = []
    function add(file, what) {
        if (!file)
            return
        for (var i = 0; i < list.length; ++i) {
            if (list[i].file === file) {
                list[i].what.push(what)
                return
            }
        }
        list.push({ file: file, what: [what] })
    }
    if (p.picture) {
        add(p.sizeFrom, "size")
        add(p.fpsFrom, "fps")
        add(p.videoFrom, "video")
    }
    if (p.sound)
        add(p.audioFrom, "sound")
    return list
}

function samePlan(a, b) {
    return !!a && !!b && a.picture === b.picture && a.sound === b.sound && a.targetHeight === b.targetHeight
        && a.fpsNum === b.fpsNum && a.fpsDen === b.fpsDen && a.videoKbps === b.videoKbps
        && a.audioKbps === b.audioKbps
}
