import QtQuick
import Drift

// Dafin: what happens when an export finishes, chosen in the progress dialog's "When Done"
// drop-down (EditorState.preferences.exportWhenDone): nothing, a short sound of the user's choice, opening the
// folder with the file, or both. Lives once in Main.qml so it works whether or not the progress dialog is
// open, and covers both the direct export and jobs finished from the export queue. Only a finished
// export counts; a cancelled or failed one stays quiet.
Item {
    id: root

    visible: false

    ExportSoundPlayer { id: chime }

    function finished(openFolder) {
        const action = EditorState.preferences.exportWhenDone
        if (action === "sound" || action === "soundfolder")
            chime.play()
        if (action === "folder" || action === "soundfolder")
            openFolder()
    }

    Connections {
        target: EditorState
        function onExportFinished(success) {
            if (success)
                root.finished(function () { EditorState.revealLastExport() })
        }
    }

    Connections {
        target: ExportQueue
        function onJobFinished(jobId, ok, cancelled, usedCpuFallback, name, message, outputPath) {
            if (ok && !cancelled)
                root.finished(function () { ExportQueue.openOutputFolder(jobId) })
        }
    }
}
