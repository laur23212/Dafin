import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: the preview's screenshot button. What its Snapshot window asks (format, folder, set as
// thumbnail) can be changed here, and "Remember my choice" can be switched off again so the window
// comes back.
SettingsPage {
    id: page

    pageId: "screenshot"
    title: qsTr("Screenshot")

    SettingsGroupHeader {
        text: qsTr("Snapshot")
        query: page.query
    }

    SettingsRow {
        title: qsTr("Snapshot format")
        searchId: "screenshot-format"
        description: qsTr("PNG keeps every pixel exactly; JPG makes a much smaller file.")
        keywords: "screenshot snapshot picture capture image png jpg jpeg format"
        query: page.query

        ThemedComboBox {
            width: Theme.c.settingsRow.controlWidth
            textRole: "label"
            valueRole: "id"
            model: [{ id: "png", label: qsTr("PNG") }, { id: "jpg", label: qsTr("JPG") }]
            currentIndex: Math.max(0, indexOfValue(EditorState.preferences.screenshotFormat))
            onActivated: EditorState.preferences.screenshotFormat = currentValue
        }
    }

    SettingsRow {
        title: qsTr("Screenshot folder")
        searchId: "screenshot-folder"
        description: qsTr("Where the camera button under the preview saves its pictures. %1").arg(EditorState.screenshotFolder)
        keywords: "screenshot picture capture image save location directory snapshot save to"
        stacked: true
        query: page.query

        Row {
            spacing: Theme.spacingSm

            ThemedButton {
                variant: "secondary"
                text: qsTr("Change folder…")
                onClicked: Qt.callLater(() => {
                    const url = FileDialogs.openDirectory(qsTr("Screenshot folder"))
                    if (url && url.toString() !== "")
                        EditorState.screenshotFolder = url.toString()
                })
            }
            ThemedButton {
                variant: "ghost"
                text: qsTr("Use default")
                onClicked: EditorState.screenshotFolder = EditorState.defaultScreenshotFolder()
            }
        }
    }

    SettingsRow {
        title: qsTr("Set the snapshot as thumbnail")
        searchId: "screenshot-thumbnail"
        description: qsTr("Each screenshot also becomes the picture shown for this project on the start screen. It stays until you take another one this way.")
        keywords: "screenshot snapshot thumbnail cover project picture start screen"
        stacked: true
        query: page.query

        ThemedCheckBox {
            width: parent.width
            text: qsTr("Set the snapshot as thumbnail")
            checked: EditorState.preferences.screenshotSetThumbnail
            onToggled: EditorState.preferences.screenshotSetThumbnail = checked
        }
    }

    SettingsRow {
        title: qsTr("Remember my choice")
        searchId: "screenshot-remember"
        description: EditorState.preferences.screenshotRemember
            ? qsTr("On. The Snapshot window is skipped: the camera button saves at once with the choices above. Untick this to be asked every time again.")
            : qsTr("Off. The camera button opens the Snapshot window each time, where format, folder and thumbnail can be picked. Tick Remember my choice there, or here, to skip it.")
        keywords: "screenshot snapshot remember choice ask dialog window skip always"
        stacked: true
        query: page.query

        ThemedCheckBox {
            width: parent.width
            text: qsTr("Remember my choice (don't show the Snapshot window)")
            checked: EditorState.preferences.screenshotRemember
            onToggled: EditorState.preferences.screenshotRemember = checked
        }
    }
}
