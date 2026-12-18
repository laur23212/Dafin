import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window
import Drift
import "components/assistant/AssistantChatLogic.js" as ChatLogic

Item {
    id: root

    // Main owns the window; the header only asks for it.
    signal downloadsRequested()

    height: Theme.headerHeight

    ThemeSlot {
        anchors.fill: parent
        slot: "EditorHeaderBackground"
        control: root
        fallback: Component {
            Rectangle {
                anchors.fill: parent
                color: Theme.c.editorHeader.background
            }
        }
    }

    property string projectName: EditorState.projectFile.projectName

    // Disabled: external project imports (Premiere Pro, DaVinci Resolve/FCPXML, Kdenlive/Shotcut,
    // .mogrt, EDL, OTIO) need more fixing before shipping. Uncomment these entries, the open*()
    // functions below and the RecentProjectsPopup connections when the readers are stable.
    readonly property var projectFilter: [
        qsTr("Drift project (*.drift)"),
        qsTr("Dafin project in a ZIP archive (*.zip)"),
        qsTr("JSON document (*.json)"),
        qsTr("All Files (*)")
    ]
    // Dafin: Open also reads Premiere Pro and Filmora projects (as an untitled Dafin project).
    readonly property var openProjectFilter: [
        qsTr("All projects (*.drift *.zip *.prproj *.wfp)"),
        qsTr("Drift project (*.drift)"),
        qsTr("ZIP archive: a Dafin project, or files to browse (*.zip)"),
        qsTr("Premiere Pro project (*.prproj)"),
        qsTr("Filmora project (*.wfp)"),
        qsTr("JSON document (*.json)"),
        qsTr("All Files (*)")
    ]
    readonly property var projectMimeTypes: [
        "application/x-drift-project",
        "application/xml",
        "text/xml",
        "application/zip",
        "application/octet-stream"
    ]

    // Action to run after Save or Don't Save resolves. Null when idle.
    property var _pendingAfterUnsaved: null
    // Dafin: the number of the save chosen in the unsaved-changes dialog; 0 when none is awaited.
    // Only that save (or a later one) may run the pending action.
    property int _awaitedSave: 0

    // Runs `action` immediately when clean; otherwise opens the unsaved prompt.
    // Used by New / Open / Recent / Quit and the matching shortcuts.
    // Android Back: closes the topmost dialog this header owns. True if one was open, even when
    // it swallowed the key.
    function focusSearch() {
        searchField.focusField()
    }

    // Clears the field and hands the keyboard back to the editor, so shortcuts work again.
    function endSearch() {
        searchField.dismiss()
        ShellBridge.main.focusEditor()
    }

    function closeTopDialog() {
        const dialogs = [unsavedDialog, exportDialogLoader.item, exportProgressDialogLoader.item,
                         projectPropertiesDialogLoader.item, agentAccessDialog, videoSizeDialogLoader.item,
                         languageChooserDialogLoader.item, packageProgressDialog]
        for (var i = 0; i < dialogs.length; ++i) {
            const d = dialogs[i]
            if (!d || !d.visible)
                continue
            // Packaging cancels on close; the dialog's own button is the way out.
            if (d !== packageProgressDialog && (d.closePolicy & Popup.CloseOnEscape))
                d.close()
            return true
        }
        return false
    }

    function confirmIfDirty(action) {
        if (!EditorState.projectFile.hasUnsavedChanges) {
            action()
            return
        }
        root._pendingAfterUnsaved = action
        root._awaitedSave = 0
        unsavedDialog.openDialog()
    }

    // New / Open / Recent / Close all delegate to the window: it's the one place
    // that owns the confirm-if-dirty gate for these together with the start
    // screen's show/hide bookkeeping, so Ctrl+N/Ctrl+O, this header's Projects
    // menu, and the start screen's own tiles can't drift out of sync.
    function openProject() {
        ShellBridge.main.requestOpenProjectDialog()
    }

    function requestNewProject() {
        ShellBridge.main.requestNewProject()
    }

    function openRecent(path) {
        ShellBridge.main.requestOpenRecentProject(path)
    }

    function closeProject() {
        ShellBridge.main.requestCloseProject()
    }

    // Returns true when the project is clean after the attempt. False if the write failed or is
    // still pending — callers must not continue. A first save asks for the project name before
    // the picker (the name is the title, independent of the file name), so it always returns
    // false; onSaveSettled runs any action queued behind the unsaved-changes dialog.
    function writeProject(url, forUnsaved) {
        const before = EditorState.projectFile.saveRequestCount()
        EditorState.projectFile.saveProject(url)
        const request = EditorState.projectFile.saveRequestCount()
        if (forUnsaved === true && request > before)
            root._awaitedSave = request
    }

    function saveProject(forUnsaved) {
        if (EditorState.projectFile.currentProjectPath && EditorState.projectFile.currentProjectPath.length > 0) {
            root.writeProject(EditorState.fileUrl(EditorState.projectFile.currentProjectPath), forUnsaved)
            return !EditorState.projectFile.hasUnsavedChanges
        }
        projectNameDialog.forUnsaved = forUnsaved === true
        projectNameDialog.openWith(qsTr("Name your project"), EditorState.projectFile.projectName)
        return false
    }

    function saveProjectToNewFile(forUnsaved) {
        var url = FileDialogs.saveFile(qsTr("Save Project"), root.projectFilter,
                                       EditorState.projectFile.projectName, "drift", "",
                                       root.projectMimeTypes)
        if (url != "")
            root.writeProject(url, forUnsaved)
    }

    // Save As: writes the open project to a new .drift and keeps editing that one, leaving the
    // file it came from exactly as it was on disk. The suggested name is the project's plus
    // "copy", so accepting the picker's default cannot overwrite the original.
    function saveProjectAs() {
        var url = FileDialogs.saveFile(qsTr("Save Project As"), root.projectFilter,
                                       qsTr("%1 copy").arg(EditorState.projectFile.projectName), "drift", "",
                                       root.projectMimeTypes)
        if (url == "")
            return false
        EditorState.projectFile.saveProjectAs(url)
        return !EditorState.projectFile.hasUnsavedChanges
    }

    // Raw document JSON: an export, not a project file. Always asks for a path and leaves the
    // current .drift association untouched.
    function saveProjectJson() {
        var url = FileDialogs.saveFile(qsTr("Save Project JSON"),
                                       [qsTr("JSON document (*.json)")],
                                       EditorState.projectFile.projectName, "json", "",
                                       ["application/json"])
        if (url != "")
            EditorState.projectFile.saveProjectJson(url)
    }

    // Inverse of saveProjectJson. Confirms unsaved work like Open, because it replaces the
    // timeline. The JSON does not become the current project path.
    //
    // loadProjectJson() itself rejects a second call while another load is still in
    // flight (see AppController::beginProjectLoad), so this check only saves the user a
    // trip through the file dialog for a request the backend would refuse anyway.
    function openProjectJson() {
        if (ShellBridge.main.rejectIfProjectOpenPending())
            return
        root.confirmIfDirty(function () {
            var url = FileDialogs.openFile(qsTr("Open Project JSON"),
                                           [qsTr("JSON document (*.json)")],
                                           ["application/json"])
            if (url != "")
                EditorState.projectFile.loadProjectJson(url)
        })
    }

    // Disabled: external project imports (Premiere Pro, DaVinci Resolve/FCPXML, Kdenlive/Shotcut,
    // .mogrt, EDL, OTIO). Uncomment alongside the loadProject() routing in AppController once the
    // readers are stable.
    //
    // function openPremiereProject() {
    //     root.confirmIfDirty(function () {
    //         var url = FileDialogs.openFile(qsTr("Import Premiere Pro Project"),
    //                                        [qsTr("Premiere Pro project (*.prproj *.xml)"),
    //                                         qsTr("Premiere Pro project (*.prproj)"),
    //                                         qsTr("Final Cut Pro XML (*.xml)")],
    //                                        ["application/xml", "text/xml"])
    //         if (url != "")
    //             EditorState.projectFile.loadPremiereProject(url)
    //     })
    // }
    //
    // function openMogrt() {
    //     var url = FileDialogs.openFile(qsTr("Import Motion Graphics Template"),
    //                                    [qsTr("Motion Graphics Template (*.mogrt)"),
    //                                     qsTr("All Files (*)")],
    //                                    ["application/zip", "application/octet-stream"])
    //     if (url != "")
    //         EditorState.projectFile.importMogrt(url)
    // }
    //
    // function openKdenliveProject() {
    //     root.confirmIfDirty(function () {
    //         var url = FileDialogs.openFile(qsTr("Import Kdenlive / Shotcut Project"),
    //                                        [qsTr("Kdenlive & Shotcut project (*.kdenlive *.mlt)"),
    //                                         qsTr("Kdenlive project (*.kdenlive)"),
    //                                         qsTr("Shotcut project (*.mlt)")],
    //                                        ["application/xml", "text/xml", "application/x-kdenlive"])
    //         if (url != "")
    //             EditorState.projectFile.loadKdenliveProject(url)
    //     })
    // }
    //
    // function openResolveProject() {
    //     root.confirmIfDirty(function () {
    //         var url = FileDialogs.openFile(qsTr("Import DaVinci Resolve Project / FCPXML"),
    //                                        [qsTr("DaVinci Resolve project (*.drp *.fcpxml)"),
    //                                         qsTr("DaVinci Resolve project archive (*.drp)"),
    //                                         qsTr("Final Cut Pro X XML (*.fcpxml)")],
    //                                        ["application/zip", "application/octet-stream", "application/xml", "text/xml"])
    //         if (url != "")
    //             EditorState.projectFile.loadResolveProject(url)
    //     })
    // }
    //
    // function openEdlTimeline() {
    //     root.confirmIfDirty(function () {
    //         var url = FileDialogs.openFile(qsTr("Import Edit Decision List (.edl)"),
    //                                        [qsTr("Edit Decision List (*.edl)")],
    //                                        ["text/plain", "application/octet-stream"])
    //         if (url != "")
    //             EditorState.projectFile.loadEdlTimeline(url)
    //     })
    // }
    //
    // function openOtioTimeline() {
    //     root.confirmIfDirty(function () {
    //         var url = FileDialogs.openFile(qsTr("Import OpenTimelineIO (.otio)"),
    //                                        [qsTr("OpenTimelineIO sequence (*.otio)")],
    //                                        ["application/json", "text/plain", "application/octet-stream"])
    //         if (url != "")
    //             EditorState.projectFile.loadOtioTimeline(url)
    //     })
    // }

    // Save As with every source file copied in, so the result opens on a machine that has none of
    // the media. Always asks for a path: it is a different artefact from the working save.
    function packageProject() {
        var url = FileDialogs.saveFile(qsTr("Save Shareable Copy"), root.projectFilter,
                                       EditorState.projectFile.projectName, "drift", "",
                                       root.projectMimeTypes)
        if (url != "")
            EditorState.projectFile.packageProject(url)
    }

    // Dafin: Save As into a ZIP archive: one portable file with every source inside, which any
    // unzip tool opens and Dafin keeps working in (later saves only add what changed).
    function saveProjectAsZip() {
        var url = FileDialogs.saveFile(qsTr("Save as ZIP"),
                                       [qsTr("Dafin project in a ZIP archive (*.zip)")],
                                       EditorState.projectFile.projectName, "zip", "",
                                       ["application/zip"])
        if (url == "")
            return false
        EditorState.projectFile.saveProjectAs(url)
        return true
    }

    // The start screen offers these too, so they work before any project is open. The language
    // chooser here is the header's own, not Main's first-launch one, whose close resumes startup.
    function openAgentAccess() {
        agentAccessDialog.openDialog()
    }

    function exportVideo() {
        exportDialogLoader.ensure().openDialog()
    }

    // True once the user has dismissed the progress dialog while an export is
    // still running; drives the circular-progress badge next to Export.
    property bool exportProgressDismissed: false

    Connections {
        target: EditorState

        function onExportInProgressChanged() {
            if (EditorState.exportInProgress) {
                root.exportProgressDismissed = false
                exportProgressDialogLoader.ensure().openDialog()
            } else if (EditorState.exportByAgent && exportProgressDialogLoader.item) {
                // An agent's export has no one waiting on the "Export finished" state; the
                // toast reports the result and the agent gets it from export_status.
                exportProgressDialogLoader.item.close()
            }
        }
    }

    Connections {
        target: EditorState.projectFile
        function onProjectNameChanged() { root.projectName = EditorState.projectFile.projectName }
        function onSaveRequested() { root.saveProject() }
        function onSaveAsRequested() { root.saveProjectAs() }
        function onOpenRequested() { root.openProject() }
        function onNewProjectRequested() { root.requestNewProject() }
        // Dafin: runs the action waiting behind the unsaved-changes dialog, once, and only for
        // the save chosen there. unsavedDialog.visible covers a dialog dismissed with close().
        function onSaveSettled(request, current) {
            if (root._awaitedSave === 0 || request < root._awaitedSave)
                return
            // A later save is still waiting its turn; its own result decides.
            if (request < EditorState.projectFile.saveRequestCount())
                return
            root._awaitedSave = 0
            if (!current || !unsavedDialog.visible || !root._pendingAfterUnsaved)
                return
            const action = root._pendingAfterUnsaved
            root._pendingAfterUnsaved = null
            unsavedDialog.close()
            action()
        }
    }

    NameDialog {
        id: projectNameDialog
        placeholder: qsTr("Untitled Project")
        property bool forUnsaved: false
        onSubmitted: function (name) {
            EditorState.projectFile.projectName = name
            const forDialog = projectNameDialog.forUnsaved
            Qt.callLater(function () { root.saveProjectToNewFile(forDialog) })
        }
    }

    LazyLoader {
        id: exportDialogLoader
        sourceComponent: Component { ExportDialog { } }
    }

    LazyLoader {
        id: exportProgressDialogLoader
        sourceComponent: Component {
            ExportProgressDialog {
                onClosed: if (EditorState.exportInProgress) root.exportProgressDismissed = true
            }
        }
    }

    LazyLoader {
        id: projectPropertiesDialogLoader
        sourceComponent: Component { ProjectPropertiesDialog { } }
    }

    PackageProgressDialog {
        id: packageProgressDialog
    }

    LazyLoader {
        id: languageChooserDialogLoader
        sourceComponent: Component { LanguageChooserDialog { } }
    }

    AgentAccessDialog {
        id: agentAccessDialog
    }

    // Dafin: the search-bar chat and AI Fill send the user here to set up their own AI service.
    Connections {
        target: ShellBridge
        function onAiAssistSetupRequested() {
            ShellBridge.navigate("settings:ai#ai-service")
        }
    }

    LazyLoader {
        id: videoSizeDialogLoader
        sourceComponent: Component { VideoSizeDialog { } }
    }

    UnsavedChangesDialog {
        id: unsavedDialog

        // Null pending *before* close(): Dialog.close() rejects, and onRejected
        // must not wipe an action we are about to run.
        // Saving runs on a worker: the dialog stays up and the action stays queued until
        // onSaveSettled reports that this save landed and left nothing unsaved.
        onSaveChosen: root.saveProject(true)
        onDiscardChosen: {
            root._awaitedSave = 0
            const action = root._pendingAfterUnsaved
            root._pendingAfterUnsaved = null
            close()
            if (action)
                action()
        }
        onRejected: {
            root._pendingAfterUnsaved = null
            root._awaitedSave = 0
        }
    }

    // Every button here can be moved by pressing and holding it, then dragging (BarReorder).
    // The search field stays in the middle; buttons move within and between the two sides.
    BarReorder {
        id: headerReorder
        defaults: ({
            "left": ["projects", "save", "file", "edit", "tools", "workspace"],
            "right": ["learnStyle", "tutorial", "downloads", "settings", "separator1", "extras", "notifications", "separator2",
                      "agent", "chat", "shortcuts", "separator3", "exportQueue", "exportBadge", "export"]
        })
        stored: root.withChatButton(root.withLearnStyleButton(root.withTutorialButton(root.withShortcutsButton(
                    root.withMenuButtons(EditorState.preferences.barLayouts["header"])))))
        layer: headerReorderLayer
        onSaveRequested: (layout) => EditorState.preferences.setBarLayout("header", layout)
    }

    // Dafin: File, Edit and Tools replaced the Video button; a header arranged before gets the
    // three where its Video button was.
    function withMenuButtons(saved) {
        if (!saved)
            return saved
        const result = {}
        for (const group in saved) {
            const list = (saved[group] || []).slice()
            const at = list.indexOf("video")
            if (at >= 0)
                list.splice(at, 1, "file", "edit", "tools")
            result[group] = list
        }
        return result
    }

    // Dafin: a header arranged before the Shortcuts button existed gets it beside Agent rather
    // than at the end of the right side, where BarReorder puts a new item.
    function withShortcutsButton(saved) {
        if (!saved)
            return saved
        for (const group in saved) {
            if ((saved[group] || []).indexOf("shortcuts") >= 0)
                return saved
        }
        const result = {}
        let placed = false
        for (const group in saved) {
            const list = (saved[group] || []).slice()
            const at = list.indexOf("agent")
            if (at >= 0 && !placed) {
                list.splice(at + 1, 0, "shortcuts")
                placed = true
            }
            result[group] = list
        }
        return result
    }

    // Dafin: a header arranged before the AI chat button existed gets it right of Agent, not at
    // the end of the right side.
    function withChatButton(saved) {
        if (!saved)
            return saved
        for (const group in saved) {
            if ((saved[group] || []).indexOf("chat") >= 0)
                return saved
        }
        const result = {}
        let placed = false
        for (const group in saved) {
            const list = (saved[group] || []).slice()
            const at = list.indexOf("agent")
            if (at >= 0 && !placed) {
                list.splice(at + 1, 0, "chat")
                placed = true
            }
            result[group] = list
        }
        return result
    }

    // Dafin: a header arranged before the Tutorial button existed gets it left of the Marketplace
    // button (else left of Settings), not at the end of the right side.
    function withTutorialButton(saved) {
        if (!saved)
            return saved
        for (const group in saved) {
            if ((saved[group] || []).indexOf("tutorial") >= 0)
                return saved
        }
        const result = {}
        let placed = false
        for (const group in saved) {
            const list = (saved[group] || []).slice()
            if (!placed) {
                let at = list.indexOf("downloads")
                if (at < 0)
                    at = list.indexOf("settings")
                if (at >= 0) {
                    list.splice(at, 0, "tutorial")
                    placed = true
                }
            }
            result[group] = list
        }
        return result
    }

    // Dafin: a header arranged before the Learn my style button existed gets it left of the
    // Tutorial button (else left of Marketplace or Settings).
    function withLearnStyleButton(saved) {
        if (!saved)
            return saved
        for (const group in saved) {
            if ((saved[group] || []).indexOf("learnStyle") >= 0)
                return saved
        }
        const result = {}
        let placed = false
        for (const group in saved) {
            const list = (saved[group] || []).slice()
            if (!placed) {
                let at = list.indexOf("tutorial")
                if (at < 0)
                    at = list.indexOf("downloads")
                if (at < 0)
                    at = list.indexOf("settings")
                if (at >= 0) {
                    list.splice(at, 0, "learnStyle")
                    placed = true
                }
            }
            result[group] = list
        }
        return result
    }

    readonly property var headerItems: ({
        "projects": projectsComponent,
        "save": saveComponent,
        "file": fileComponent,
        "edit": editComponent,
        "tools": toolsComponent,
        "workspace": workspaceComponent,
        "learnStyle": learnStyleComponent,
        "tutorial": tutorialComponent,
        "downloads": downloadsComponent,
        "settings": settingsComponent,
        "separator1": separatorComponent,
        "extras": extrasComponent,
        "notifications": notificationsComponent,
        "separator2": separatorComponent,
        "agent": agentComponent,
        "chat": chatComponent,
        "shortcuts": shortcutsComponent,
        "separator3": separatorComponent,
        "exportBadge": exportBadgeComponent,
        "export": exportComponent,
        "exportQueue": exportQueueComponent
    })

    Component {
        id: projectsComponent
        EditorHeaderProjectsButton {
            projectName: root.projectName
            onOpenFileRequested: root.openProject()
            onNewProjectRequested: root.requestNewProject()
            onOpenRecentRequested: (path) => root.openRecent(path)
            onCloseProjectRequested: root.closeProject()
            onSaveAsRequested: root.saveProjectAs()
            onPackageRequested: root.packageProject()
            onSaveZipRequested: root.saveProjectAsZip()
            onSaveJsonRequested: root.saveProjectJson()
            onOpenJsonRequested: root.openProjectJson()
            onPropertiesRequested: projectPropertiesDialogLoader.ensure().openDialog()
        }
    }

    Component {
        id: saveComponent
        IconButton {
            glyph: Theme.icons.save
            variant: "ghost"
            text: qsTr("Save")
            tooltip: {
                const keys = EditorState.shortcutFor("save")
                return keys.length > 0 ? qsTr("Save project (%1)").arg(Theme.shortcutDisplay(keys))
                                       : qsTr("Save project")
            }
            onClicked: root.saveProject()
        }
    }

    // Dafin: File, Edit and Tools menus.
    Component {
        id: fileComponent
        EditorHeaderFileButton {
            header: root
            onVideoSizeRequested: videoSizeDialogLoader.ensure().openDialog()
            onPropertiesRequested: projectPropertiesDialogLoader.ensure().openDialog()
        }
    }
    Component { id: editComponent; EditorHeaderEditButton { } }
    Component { id: toolsComponent; EditorHeaderToolsButton { } }

    // Dafin: Learn my style. Opens a small menu to pick the style being edited, make a new one, remove one,
    // and start or stop learning (EditorHeaderStyleButton). Lit while learning.
    Component { id: learnStyleComponent; EditorHeaderStyleButton { } }

    Component { id: tutorialComponent; EditorHeaderTutorialButton { } }
    Component { id: downloadsComponent; EditorHeaderDownloadsButton { } }
    Component { id: settingsComponent; EditorHeaderSettingsButton { } }
    Component { id: separatorComponent; EditorHeaderSeparator { } }
    Component { id: extrasComponent; EditorHeaderExtrasButton { } }
    Component { id: notificationsComponent; EditorHeaderNotificationsButton { } }

    Component {
        id: agentComponent
        IconButton {
            glyph: Theme.icons.bot
            variant: "ghost"
            text: qsTr("Agent")
            active: EditorState.mcp.running || agentAccessDialog.opened
            tooltip: EditorState.mcp.running ? qsTr("Agent access is on") : qsTr("Agent access")
            onClicked: root.openAgentAccess()
        }
    }

    // Dafin: shows and hides the floating AI chat window (AssistantWindow). Only there when there
    // is someone to talk to or watch: Dafin's own AI set up, or an outside assistant connected
    // through Agent access.
    Component {
        id: chatComponent
        IconButton {
            readonly property bool barVisible: ChatLogic.chatButtonVisible(Assistant.ready, EditorState.mcp.agents)
            visible: barVisible
            glyph: Theme.icons.messageCircle
            variant: "ghost"
            active: ShellBridge.chatWindowOpen
            tooltip: ShellBridge.chatWindowOpen ? qsTr("Hide the AI chat") : qsTr("AI chat")
            Accessible.name: tooltip
            onClicked: ShellBridge.chatWindowRequested("toggle", "")
        }
    }

    // Dafin: the project's workspaces (separate timelines), switched from one menu.
    Component { id: workspaceComponent; EditorHeaderWorkspaceButton { } }

    // Dafin: every keyboard shortcut, and changing them, one click away.
    Component { id: shortcutsComponent; EditorHeaderShortcutsButton { } }

    Component {
        id: exportBadgeComponent
        EditorHeaderExportBadge {
            dismissed: root.exportProgressDismissed
            onReopenRequested: {
                root.exportProgressDismissed = false
                exportProgressDialogLoader.ensure().openDialog()
            }
        }
    }

    // Dafin: the background export queue (hidden while it is empty).
    Component { id: exportQueueComponent; EditorHeaderExportQueueButton { } }

    Component {
        id: exportComponent
        EditorHeaderExportButton {
            onExportRequested: root.exportVideo()
        }
    }

    EditorHeaderHairline { }

    // The three groups used to be independently anchored, so at narrow widths
    // they overlapped instead of compressing. A RowLayout arbitrates the space.
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.pagePadding
        anchors.rightMargin: Theme.pagePadding
        anchors.verticalCenterOffset: 1
        spacing: Theme.spacingLg

        // --- Left: project switcher + save ------------------------------------
        Row {
            id: headerLeftRow
            Layout.alignment: Qt.AlignVCenter
            Layout.preferredHeight: root.height
            spacing: Theme.spacingLg
            Component.onCompleted: headerReorder.registerGroup("left", headerLeftRow)
            Repeater {
                model: headerReorder.layout["left"]
                delegate: BarSlot { reorder: headerReorder; group: "left"; items: root.headerItems; tourPrefix: "bar." }
            }
        }

        // Absorbs leftover space so the groups stay apart but can compress.
        Item {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
        }

        EditorHeaderSearchField {
            id: searchField
            Layout.alignment: Qt.AlignVCenter
            Layout.fillWidth: true
            Layout.minimumWidth: 220
            Layout.maximumWidth: 520
            onExportRequested: root.exportVideo()
            onDownloadsRequested: root.downloadsRequested()
            onLanguageRequested: languageChooserDialogLoader.ensure().openFromHeader()
            onVideoSizeRequested: videoSizeDialogLoader.ensure().openDialog()
            onSearchFinished: root.endSearch()
        }

        Item {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
        }

        // --- Right: appearance | extras | agent | infrequent | export ------
        Row {
            id: headerRightRow
            Layout.alignment: Qt.AlignVCenter
            Layout.preferredHeight: root.height
            spacing: Theme.spacingSm
            Component.onCompleted: headerReorder.registerGroup("right", headerRightRow)
            Repeater {
                model: headerReorder.layout["right"]
                delegate: BarSlot { reorder: headerReorder; group: "right"; items: root.headerItems; tourPrefix: "bar." }
            }
        }
    }

    // Dafin tutorial: the search field is a tour target ("header.search"); the buttons get theirs
    // from BarSlot ("bar.<item id>").
    TourTarget { tourId: "header.search"; target: searchField }

    BarReorderLayer {
        id: headerReorderLayer
        reorder: headerReorder
    }
}
