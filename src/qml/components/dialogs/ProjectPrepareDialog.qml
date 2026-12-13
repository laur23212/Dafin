import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: proxies and reversed renders are deleted when Dafin closes, so opening a project makes
// them again. This shows what is being loaded until that is done. "Continue editing" only hides
// it: the work goes on in the background.
ThemedDialog {
    id: root

    property int proxyTotal: 0
    property int reverseTotal: 0
    property int reverseDone: 0

    readonly property int proxiesLeft: AssetLibrary.proxyQueuedCount + (AssetLibrary.proxyBusy ? 1 : 0)
    readonly property int proxiesDone: Math.max(0, proxyTotal - proxiesLeft)
    readonly property bool onProxies: proxyTotal > 0 && proxiesLeft > 0
    readonly property int total: proxyTotal + reverseTotal

    title: qsTr("Loading your files")
    preferredWidth: 420
    showFooter: false
    showAccept: false
    showReject: false
    acceptOnReturn: false
    closePolicy: Popup.CloseOnEscape

    function prepare() {
        root.reverseDone = 0
        root.proxyTotal = AssetLibrary.restoreProxies()
        root.reverseTotal = EditorState.restoreReversedClips()
        if (root.total > 0)
            root.open()
    }

    function closeWhenDone() {
        if (root.proxiesLeft === 0 && !EditorState.reverseRendering)
            root.close()
    }

    // Later, because one queued render ends just before the next begins.
    onProxiesLeftChanged: Qt.callLater(root.closeWhenDone)

    Connections {
        target: EditorState

        function onReverseRenderingChanged() { Qt.callLater(root.closeWhenDone) }
        function onReverseRenderFinished(ok, message) { root.reverseDone += 1 }
    }

    contentItem: Column {
        spacing: Theme.spacing2xl
        width: parent ? parent.width : 388

        LabelledProgressRing {
            width: parent.width
            value: root.total > 0
                   ? (root.proxiesDone + root.reverseDone
                      + (root.onProxies ? AssetLibrary.proxyProgress : EditorState.reverseRenderProgress))
                     / root.total
                   : 0
            indeterminate: value <= 0
        }

        ThemedLabel {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            size: "sm"
            elide: Text.ElideMiddle
            text: root.onProxies
                  ? qsTr("Loading %1 (%2 of %3)").arg(AssetLibrary.proxyCurrentName)
                        .arg(root.proxiesDone + 1).arg(root.total)
                  : qsTr("Reversing %1 (%2 of %3)").arg(EditorState.reverseRenderName)
                        .arg(Math.min(root.proxyTotal + root.reverseDone + 1, root.total))
                        .arg(root.total)
        }

        // Why there is something to wait for.
        Column {
            width: parent.width
            spacing: Theme.spacingLg

            Repeater {
                model: [
                    qsTr("Dafin is making light preview copies, so your videos play smoothly while you edit."),
                    qsTr("The copies are deleted when you close Dafin, so they don't fill up your storage. Your original files are not touched."),
                    qsTr("Long videos can take a few minutes. If you continue now, playback may stutter until this finishes.")
                ]

                ThemedLabel {
                    required property string modelData
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    size: "xs"
                    wrapMode: Text.WordWrap
                    text: modelData
                }
            }
        }

        ThemedButton {
            anchors.right: parent.right
            variant: "secondary"
            text: qsTr("Continue editing")
            onClicked: root.close()
        }
    }
}
