pragma ComponentBehavior: Bound
import QtQuick
import Drift

// Dafin: the header's File menu. Project files, import, export and settings; "Video size and
// layout" (the old Video button) is here with the other project settings.
EditorHeaderMenuButton {
    id: fileButton
    // EditorHeader, which owns the save and open flows and their dialogs.
    required property var header
    signal videoSizeRequested()
    signal propertiesRequested()
    // Read as File opens: the list looks at the files on disk. The open project is not an entry,
    // as in the project switcher.
    property var recent: []
    onAboutToShow: recent = EditorState.projectFile.recentProjects.filter(
                       p => p.path !== EditorState.projectFile.currentProjectPath).slice(0, 10)

    glyph: Theme.icons.fileText
    text: qsTr("File")

    EditorHeaderMenuItem {
        text: qsTr("New project")
        shortcutId: "newProject"
        onTriggered: fileButton.header.requestNewProject()
    }
    EditorHeaderMenuItem {
        text: qsTr("Open project…")
        shortcutId: "open"
        onTriggered: fileButton.header.openProject()
    }
    ThemedContextMenu {
        id: recentMenu
        title: qsTr("Open recent")
        implicitWidth: 270
        enabled: recentEntries.count > 0

        Instantiator {
            id: recentEntries
            // The open project is not an entry, as in the project switcher.
            model: fileButton.recent
            delegate: ThemedMenuItem {
                required property var modelData
                text: modelData.name
                enabled: modelData.exists
                onTriggered: fileButton.header.openRecent(modelData.path)
            }
            onObjectAdded: (index, object) => recentMenu.insertItem(index, object)
            onObjectRemoved: (index, object) => recentMenu.removeItem(object)
        }
    }
    EditorHeaderMenuItem {
        text: qsTr("Import media…")
        enabled: !MediaImport.importing
        onTriggered: MediaImport.browseAndImport()
    }
    // Dafin: greyed out unless some of the project's media is missing.
    EditorHeaderMenuItem {
        text: qsTr("Find missing media…")
        enabled: {
            void AssetLibrary.badgeRevision
            return EditorState.bin.missingMediaCount() > 0
        }
        onTriggered: {
            if (ShellBridge.main && ShellBridge.main.openMissingMedia)
                ShellBridge.main.openMissingMedia()
        }
    }
    ThemedMenuSeparator { }
    EditorHeaderMenuItem {
        text: qsTr("Save project")
        shortcutId: "save"
        onTriggered: fileButton.header.saveProject()
    }
    EditorHeaderMenuItem {
        text: qsTr("Save project as…")
        shortcutId: "saveAs"
        onTriggered: fileButton.header.saveProjectAs()
    }
    EditorHeaderMenuItem {
        text: qsTr("Save as ZIP…")
        onTriggered: fileButton.header.saveProjectAsZip()
    }
    EditorHeaderMenuItem {
        text: qsTr("Save shareable copy…")
        onTriggered: fileButton.header.packageProject()
    }
    EditorHeaderMenuItem {
        text: qsTr("Open project JSON…")
        onTriggered: fileButton.header.openProjectJson()
    }
    EditorHeaderMenuItem {
        text: qsTr("Save project JSON…")
        onTriggered: fileButton.header.saveProjectJson()
    }
    ThemedMenuSeparator { }
    EditorHeaderMenuItem {
        text: qsTr("Export video…")
        enabled: !EditorState.exportInProgress
        onTriggered: fileButton.header.exportVideo()
    }
    ThemedMenuSeparator { }
    EditorHeaderMenuItem {
        text: qsTr("Video size and layout…")
        onTriggered: fileButton.videoSizeRequested()
    }
    EditorHeaderMenuItem {
        text: qsTr("Project properties…")
        onTriggered: fileButton.propertiesRequested()
    }
    ThemedMenuSeparator { }
    EditorHeaderMenuItem {
        text: qsTr("Settings…")
        onTriggered: ShellBridge.main.openSettings()
    }
    EditorHeaderMenuItem {
        text: qsTr("Keyboard shortcuts…")
        onTriggered: ShellBridge.main.openSettings("keymap")
    }
    ThemedMenuSeparator { }
    EditorHeaderMenuItem {
        text: qsTr("Close project")
        onTriggered: fileButton.header.closeProject()
    }
    EditorHeaderMenuItem {
        text: qsTr("Exit")
        // The window's own close, so unsaved work is asked about.
        onTriggered: ShellBridge.main.close()
    }
}
