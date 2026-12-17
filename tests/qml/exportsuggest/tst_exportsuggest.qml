import QtQuick
import QtTest
import "../../../src/qml/components/dialogs/ExportSuggest.js" as Suggest

// "Match my best files" takes the highest of each spec and never more than the files have;
// "Recommended" lies between the files' lowest and highest.
TestCase {
    name: "ExportSuggest"

    readonly property var uhdProject: ({ width: 3840, height: 2160, fps: 25 })
    readonly property var hdProject: ({ width: 1920, height: 1080, fps: 30 })

    function video(name, w, h, fps, mbps, seconds, more) {
        return Object.assign({ name: name, width: w, height: h, fps: fps, videoKbps: mbps * 1000, rate: 1,
                               pictureSeconds: seconds }, more || {})
    }
    function sound(name, kbps, seconds) {
        return { name: name, audioKbps: kbps, audioLossless: false, soundSeconds: seconds }
    }

    function test_matchTakesTheHighestOfEach() {
        const files = [video("cam.mp4", 3840, 2160, 25, 100, 10), video("phone.mp4", 1920, 1080, 50, 20, 60),
                       sound("song.mp3", 320, 70), sound("voice.m4a", 192, 70)]
        const p = Suggest.plan("match", files, uhdProject, "h264")
        compare([p.width, p.height, p.fps, p.videoKbps, p.audioKbps], [3840, 2160, 50, 100000, 320])
        const from = Suggest.sources(p)
        compare(from.length, 3)
        compare(from[0].file, "cam.mp4")
        compare(from[0].what, ["size", "video"])
        compare(from[1].file, "phone.mp4")
        compare(from[2].file, "song.mp3")
    }

    function test_neverMoreThanTheFilesHave() {
        // 4K with 192 kbps sound: not 8K, not 320 kbps, also in an 8K project.
        const files = [video("cam.mp4", 3840, 2160, 30, 60, 10, { audioKbps: 189, soundSeconds: 10 })]
        const p = Suggest.plan("match", files, { width: 7680, height: 4320, fps: 60 }, "h264")
        compare([p.width, p.height, p.fps, p.videoKbps, p.audioKbps], [3840, 2160, 30, 60000, 192])
        verify(p.belowProject)
    }

    function test_matchGoesAboveASmallerProject() {
        const p = Suggest.plan("match", [video("cam.mp4", 3840, 2160, 60, 95.4, 10)], hdProject, "h264")
        compare([p.targetHeight, p.width, p.height, p.fps, p.videoKbps], [2160, 3840, 2160, 60, 95000])
        verify(!p.belowProject)
        verify(!p.sound)
    }

    function test_cameraFilesWithUncompressedSound() {
        // The camera's own numbers: 4K, 25 fps, 101.352 Mbps, PCM.
        const files = [video("C0531.MP4", 3840, 2160, 25, 101.352, 10,
                             { audioKbps: 1536, audioLossless: true, soundSeconds: 10 })]
        const m = Suggest.plan("match", files, uhdProject, "h264")
        compare([m.targetHeight, m.fpsNum, m.videoKbps, m.audioKbps], [0, 0, 100000, 320])
        verify(m.losslessSound)
        verify(!m.videoLimited)
        const r = Suggest.plan("recommended", files, uhdProject, "h264")
        compare([r.targetHeight, r.fpsNum, r.videoKbps, r.audioKbps], [0, 0, 45000, 320])
        verify(r.videoTrimmed)
        verify(Suggest.plan("match", [video("raw.mov", 3840, 2160, 25, 700, 5)], uhdProject, "h264").videoLimited)
    }

    function test_recommendedIsTheAverageByTime() {
        const half = [video("uhd.mp4", 3840, 2160, 25, 24, 30), video("hd.mp4", 1920, 1080, 50, 8, 30),
                      sound("a.mp3", 320, 10), sound("b.mp3", 128, 30)]
        const p = Suggest.plan("recommended", half, uhdProject, "h264")
        compare(p.height, 1440)          // between 1080 and 2160
        compare(p.videoKbps, 16000)
        compare(p.audioKbps, 192)        // 176: 160 and 192 are equally near
        const mostlyHd = [video("uhd.mp4", 3840, 2160, 25, 24, 2), video("hd.mp4", 1920, 1080, 50, 8, 100)]
        const q = Suggest.plan("recommended", mostlyHd, uhdProject, "h264")
        compare(q.height, 1080)
        compare(q.fps, 50)               // the rate used the longest, never 37.5
    }

    function test_recommendedIsNeverAboveMatch() {
        const rates = [24, 25, 29.97, 43, 60], sizes = [[1280, 720], [1080, 1920], [3840, 2160], [4096, 2160], [2704, 1520]]
        for (let i = 0; i < 200; ++i) {
            const files = []
            for (let k = 0; k <= i % 4; ++k) {
                const s = sizes[(i + k * 3) % sizes.length]
                files.push(video("f" + k, s[0], s[1], rates[(i * 2 + k) % rates.length], 1 + (i * 37 + k * 53) % 140, 1 + (i * 7 + k) % 60,
                                 { audioKbps: 60 + (i * 31 + k * 71) % 300, soundSeconds: 5 }))
            }
            for (const project of [uhdProject, hdProject, { width: 1080, height: 1920, fps: 30 }]) {
                const m = Suggest.plan("match", files, project, "h264")
                const r = Suggest.plan("recommended", files, project, "h264")
                verify(r.height <= m.height && r.fps <= m.fps + 0.1 && r.videoKbps <= m.videoKbps && r.audioKbps <= m.audioKbps,
                       JSON.stringify([files, project, m, r]))
                verify(m.width % 2 === 0 && m.height % 2 === 0 && m.height > 0)
            }
        }
    }

    function test_frameRates() {
        function fps(f, project) { return Suggest.plan("match", [f], project, "h264") }
        compare(fps(video("a", 1920, 1080, 29.97, 8, 5), hdProject).fpsNum, 0)     // follows the 30 fps project
        compare(fps(video("a", 1920, 1080, 29.87, 8, 5), uhdProject).fpsNum, 30000) // a phone's wandering rate
        compare(fps(video("a", 1920, 1080, 43, 8, 5), hdProject).fpsNum, 43)
        // 100 fps slowed to a quarter has 25 new frames a second; slowed 25 fps stays at 25.
        compare(fps(video("a", 1920, 1080, 100, 8, 5, { rate: 0.25 }), uhdProject).fps, 25)
        compare(fps(video("a", 1920, 1080, 25, 8, 5, { rate: 0.5 }), uhdProject).fps, 25)
    }

    function test_shapes() {
        const portrait = { width: 1080, height: 1920, fps: 30 }
        let p = Suggest.plan("match", [video("phone", 2160, 3840, 30, 50, 5)], portrait, "h264")
        compare([p.width, p.height], [2160, 3840])
        p = Suggest.plan("match", [video("cinema", 4096, 2160, 24, 50, 5)], hdProject, "h264")
        compare([p.width, p.height], [3840, 2160])
        p = Suggest.plan("match", [video("odd", 1920, 1088, 30, 10, 5)], hdProject, "h264")
        compare(p.targetHeight, 0)
    }

    function test_missingInformation() {
        compare(Suggest.plan("match", [], hdProject, "h264").picture, false)
        compare(Suggest.plan("match", undefined, hdProject, "h264").sound, false)
        const p = Suggest.plan("match", [video("x.mkv", 1920, 1080, 0, 0, 5)], hdProject, "h264")
        verify(p.picture && p.videoGuessed)
        compare(p.videoKbps, 12000)
        compare(p.fpsNum, 0)
        const s = Suggest.plan("match", [sound("a.mp3", 256, 5)], hdProject, "h264")
        compare([s.picture, s.sound, s.audioKbps], [false, true, 256])
    }
}
