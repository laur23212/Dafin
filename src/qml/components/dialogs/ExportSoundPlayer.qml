import QtQuick
import QtMultimedia
import Drift

// Dafin: plays the "export finished" sound the user picked (Settings > General): one of the five
// built-in ones, or their own file. MediaPlayer rather than SoundEffect so a custom file can be
// WAV, MP3, OGG, FLAC or M4A. `play()` plays the chosen one; `play("ding")` or `play("custom")`
// plays that one without changing the setting (the preview button in Settings).
Item {
    id: root

    visible: false

    readonly property var builtIn: ["chime", "ding", "marimba", "success", "pop"]

    function urlFor(sound) {
        if (sound === "custom") {
            const path = EditorState.preferences.exportSoundCustomPath
            if (path !== "")
                return EditorState.exportFolderUrl(path)
            sound = "success"
        }
        if (builtIn.indexOf(sound) < 0)
            sound = "success"
        return "qrc:/qt/qml/Drift/resources/sounds/export-sound-" + sound + ".wav"
    }

    function play(sound) {
        player.stop()
        player.source = urlFor(sound !== undefined ? sound : EditorState.preferences.exportSound)
        player.play()
    }

    MediaPlayer {
        id: player
        audioOutput: AudioOutput { volume: 0.8 }
    }
}
