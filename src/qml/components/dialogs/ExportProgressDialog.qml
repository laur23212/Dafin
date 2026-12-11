import QtQuick
import QtQuick.Controls.Basic
import Drift
import "ExportQualityTiers.js" as Tiers

// Shows live progress for a background export. Closable while the export keeps
// running; EditorHeader reopens it via the circular-progress badge next to the
// Export button when it's been dismissed mid-export. Cancel stops the encoder.
ThemedDialog {
    id: root

    title: EditorState.exportInProgress ? qsTr("Exporting video") : qsTr("Export")
    preferredWidth: Theme.dialogWidthSm
    // Dafin: set when the export's worker process crashed or hung (exportWorkerFailed); the
    // dialog then says so and its main button retries.
    property string workerProblem: ""
    // Cancel export is the primary destructive action while busy; Close dismisses
    // the dialog without stopping the job (badge in the header reopens it).
    showAccept: EditorState.exportInProgress || workerProblem.length > 0
    acceptText: EditorState.exportInProgress ? qsTr("Cancel export") : qsTr("Retry export")
    acceptVariant: EditorState.exportInProgress ? "destructive" : "primary"
    acceptOnReturn: false
    rejectText: qsTr("Close")
    rejectVariant: "secondary"

    // Dafin: true once the last export finished successfully; cleared when the next one starts.
    property bool exportSucceeded: false
    Connections {
        target: EditorState
        function onExportFinished(success) { root.exportSucceeded = success }
        function onExportInProgressChanged() {
            if (EditorState.exportInProgress)
                root.exportSucceeded = false
        }
    }

    function openDialog() {
        open()
    }

    onAccepted: {
        if (EditorState.exportInProgress)
            EditorState.cancelExport()
        else if (workerProblem.length > 0)
            EditorState.retryExport()
    }

    // Dafin: time remaining, from how fast the progress has been moving. Measured from the first
    // progress this dialog sees, blending the average speed with the recent one so a slow start or
    // a quick stretch does not make the number jump; it says "estimating" for the first seconds.
    property double etaStart: 0
    property double etaBaseProgress: 0
    property double etaLastMs: 0
    property double etaLastProgress: 0
    property double etaRate: 0 // fraction of the export per second, smoothed
    property int etaSeconds: -1

    function etaReset() {
        etaStart = 0
        etaBaseProgress = 0
        etaLastMs = 0
        etaLastProgress = 0
        etaRate = 0
        etaSeconds = -1
    }

    function etaUpdate() {
        const p = EditorState.exportProgress
        if (!EditorState.exportInProgress || !(p > 0))
            return
        const now = Date.now()
        if (etaStart === 0) {
            etaStart = now
            etaBaseProgress = p
            etaLastMs = now
            etaLastProgress = p
            return
        }
        const dt = (now - etaLastMs) / 1000
        if (dt >= 1.0 && p > etaLastProgress) {
            const instant = (p - etaLastProgress) / dt
            etaRate = etaRate > 0 ? 0.7 * etaRate + 0.3 * instant : instant
            etaLastMs = now
            etaLastProgress = p
        }
        const elapsed = (now - etaStart) / 1000
        const average = elapsed > 0 ? (p - etaBaseProgress) / elapsed : 0
        const rate = etaRate > 0 ? 0.5 * etaRate + 0.5 * average : average
        etaSeconds = elapsed >= 3 && rate > 0 ? Math.max(0, Math.round((1 - p) / rate)) : -1
    }

    Connections {
        target: EditorState
        function onExportWorkerFailed(message) { root.workerProblem = message }
        function onExportInProgressChanged() {
            root.etaReset()
            if (EditorState.exportInProgress)
                root.workerProblem = ""
        }
        function onExportProgressChanged() { root.etaUpdate() }
    }

    contentItem: Column {
        spacing: Theme.spacing2xl
        width: parent ? parent.width : 308

        LabelledProgressRing {
            width: parent.width
            value: EditorState.exportProgress
            indeterminate: EditorState.exportInProgress && EditorState.exportProgress <= 0
        }

        ThemedLabel {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            size: "sm"
            wrapMode: Text.WordWrap
            text: EditorState.exportInProgress
                  ? qsTr("Rendering your video. Close to keep editing, or cancel to stop.")
                  : root.workerProblem.length > 0 ? root.workerProblem
                  : qsTr("Export finished.")
        }

        ThemedLabel {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            size: "sm"
            visible: EditorState.exportInProgress
            height: visible ? implicitHeight : 0
            text: root.etaSeconds >= 0
                  ? qsTr("Time remaining: %1").arg(Tiers.fmtDuration(root.etaSeconds))
                  : qsTr("Estimating the time remaining…")
        }

        // Dafin: "When Done", as in Filmora. Opening the drop-down is also how the chime is turned
        // off. Opening the folder is for computers; a phone has no folder to open.
        Column {
            width: parent.width
            spacing: Theme.spacingSm

            ThemedLabel {
                text: qsTr("When Done:")
                size: "sm"
            }

            ThemedComboBox {
                id: whenDoneCombo
                width: parent.width
                textRole: "label"
                valueRole: "id"
                model: Qt.platform.os === "android" || Qt.platform.os === "ios"
                       ? [{ id: "none", label: qsTr("Do nothing") },
                          { id: "sound", label: qsTr("Sound reminder") }]
                       : [{ id: "none", label: qsTr("Do nothing") },
                          { id: "sound", label: qsTr("Sound reminder") },
                          { id: "folder", label: qsTr("Open the folder") },
                          { id: "soundfolder", label: qsTr("Sound reminder and open the folder") }]
                currentIndex: Math.max(0, indexOfValue(EditorState.preferences.exportWhenDone))
                onActivated: EditorState.preferences.exportWhenDone = currentValue
            }
        }

        // Dafin: after a finished export, a button to open the folder with the file, for anyone who
        // forgot where it was saved. Computers only; a phone has no folder to open.
        ThemedButton {
            width: parent.width
            variant: "secondary"
            glyph: Theme.icons.folder
            text: qsTr("Open the folder")
            visible: root.exportSucceeded && !EditorState.exportInProgress
                     && root.workerProblem.length === 0
                     && Qt.platform.os !== "android" && Qt.platform.os !== "ios"
            onClicked: EditorState.revealLastExport()
        }

        // The finished state used to be that sentence and nothing else — the file was on the
        // device and every way to it was outside the app. Both actions publish to the gallery
        // first, which is a second full copy of the video and the reason it is not done as part
        // of the export.
        //
        // Bound to canShareExport rather than to "the export ended": the publish runs on a
        // worker, so it is false again for as long as either button's copy is in flight, and
        // that is exactly when neither should be pressable.
        Row {
            width: parent.width
            spacing: Theme.androidTouchGap
            visible: !EditorState.exportInProgress && EditorState.canShareExport

            ThemedButton {
                width: (parent.width - parent.spacing) / 2
                height: Theme.androidMinTouchTarget
                variant: "secondary"
                glyph: Theme.icons.play
                text: qsTr("Play")
                onClicked: EditorState.playLastExport()
            }

            ThemedButton {
                width: (parent.width - parent.spacing) / 2
                height: Theme.androidMinTouchTarget
                variant: "primary"
                glyph: Theme.icons.upload
                text: qsTr("Share")
                onClicked: EditorState.shareLastExport()
            }
        }

        // Dafin: a quiet link at the bottom, under "When Done" while rendering (and under the
        // Play / Share buttons once it is finished). Opens the donation window.
        DonateLink {
            width: parent.width
        }
    }
}
