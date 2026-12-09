import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Drift

// Dafin: the window the preview's camera button opens, as in Filmora: format, folder, and whether
// the picture also becomes the project's thumbnail. "Remember my choice" saves the answers and the
// window is skipped from then on (Settings > Screenshot changes the answers and brings it back).
ThemedDialog {
    id: root

    title: qsTr("Snapshot")
    preferredWidth: Theme.dialogWidthMd
    acceptText: qsTr("OK")
    rejectText: qsTr("Cancel")

    property string format: "png"
    property string folder: ""
    property bool setThumbnail: false
    property bool remember: false

    // file:///C:/x -> C:/x, file:///home/x -> /home/x; anything else is returned as it is.
    function localPath(u) {
        let s = u.toString()
        if (!s.startsWith("file:"))
            return s
        s = decodeURIComponent(s.substring(5)).replace(/^\/\//, "")
        return /^\/[A-Za-z]:/.test(s) ? s.substring(1) : s
    }

    // Called by the camera button: saves at once when the choice was remembered, else asks.
    function request() {
        if (EditorState.preferences.screenshotRemember) {
            EditorState.savePreviewScreenshot(EditorState.preferences.screenshotFormat, "",
                                              EditorState.preferences.screenshotSetThumbnail)
            return
        }
        format = EditorState.preferences.screenshotFormat
        folder = EditorState.screenshotFolder
        setThumbnail = EditorState.preferences.screenshotSetThumbnail
        remember = false
        open()
    }

    onAccepted: {
        if (remember) {
            EditorState.preferences.screenshotFormat = format
            EditorState.screenshotFolder = folder
            EditorState.preferences.screenshotSetThumbnail = setThumbnail
            EditorState.preferences.screenshotRemember = true
        }
        EditorState.savePreviewScreenshot(format, folder, setThumbnail)
    }

    ColumnLayout {
        width: parent.width
        spacing: Theme.spacingMd

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingMd

            ThemedLabel {
                text: qsTr("Snapshot Format:")
                Layout.preferredWidth: 130
            }
            ThemedComboBox {
                id: formatCombo
                Layout.fillWidth: true
                textRole: "label"
                valueRole: "id"
                model: [{ id: "png", label: qsTr("PNG") }, { id: "jpg", label: qsTr("JPG") }]
                currentIndex: Math.max(0, indexOfValue(root.format))
                onActivated: root.format = currentValue
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingMd

            ThemedLabel {
                text: qsTr("Save to:")
                Layout.preferredWidth: 130
            }
            ThemedLabel {
                Layout.fillWidth: true
                elide: Text.ElideMiddle
                text: Qt.platform.os === "windows" ? root.folder.replace(/\//g, "\\") : root.folder
            }
            ThemedButton {
                variant: "secondary"
                text: qsTr("Change")
                onClicked: Qt.callLater(() => {
                    const url = FileDialogs.openDirectory(qsTr("Screenshot folder"))
                    if (url && url.toString() !== "")
                        root.folder = root.localPath(url)
                })
            }
        }

        ThemedCheckBox {
            Layout.fillWidth: true
            text: qsTr("Set the snapshot as thumbnail")
            checked: root.setThumbnail
            onToggled: root.setThumbnail = checked
        }

        ThemedCheckBox {
            Layout.fillWidth: true
            text: qsTr("Remember my choice")
            checked: root.remember
            onToggled: root.remember = checked
        }
    }
}
