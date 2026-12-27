import QtQuick
import Drift

// How the editor arranges its panels. Reached from the Workspace menu (right-click Dafin >
// Change layout) and from Settings. A layout is a built-in Dafin workspace of the "filmora" family
// (Workspaces.layoutsFor); picking one makes it the open workspace, and the open timeline
// remembers it (see the layout bridge in Main.qml), so every timeline of a project can have its own.
SettingsPage {
    id: page

    pageId: "layout"
    title: qsTr("Layout")

    // The workspace-menu entry these layouts belong to.
    readonly property string familyId: "filmora"
    readonly property var layouts: {
        Workspaces.workspaces // re-read when a layout is rearranged or reset
        return Workspaces.layoutsFor(page.familyId)
    }
    readonly property bool inFamily: Workspaces.activeMenuId === page.familyId
    readonly property var timelines: EditorState.workspaces.workspaces
    readonly property bool severalTimelines: EditorState.workspaces.count > 1

    function layoutName(id) {
        for (let i = 0; i < page.layouts.length; ++i) {
            if (page.layouts[i].id === id)
                return page.layouts[i].name
        }
        const ws = Workspaces.workspace(id)
        return ws && ws.name ? ws.name : ""
    }
    function layoutIndex(id) {
        for (let i = 0; i < page.layouts.length; ++i) {
            if (page.layouts[i].id === id)
                return i
        }
        return -1
    }

    Text {
        width: parent.width
        visible: page.query.length === 0
        wrapMode: Text.WordWrap
        text: qsTr("Choose where the library, properties, preview and timeline sit. Each timeline in a project remembers its own layout, so one can be arranged like Filmora and another like Premiere Pro. Your own arrangements are in Workspaces.")
        color: Theme.c.settingsRow.foregroundMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }

    SettingsRow {
        stacked: true
        title: qsTr("Layout")
        searchId: "layout-pick"
        description: qsTr("Pick how the library, properties, preview and timeline are arranged. Each timeline in a project keeps its own layout.")
        keywords: "layout arrangement panels preview timeline library properties big preview short video default organize classic dual premiere pro davinci resolve filmora change"
        query: page.query

        Column {
            width: parent.width
            spacing: Theme.spacingLg

            // Which timeline a pick applies to, or why nothing is marked.
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: page.inFamily
                      ? (page.severalTimelines
                         ? qsTr("Applies to the open timeline, “%1”. The other timelines keep theirs.")
                               .arg(EditorState.workspaces.activeName)
                         : qsTr("A new timeline starts with the layout you were using."))
                      : qsTr("The %1 workspace is open. Pick a layout to go back to Dafin's editing view.")
                            .arg(Workspaces.workspace(Workspaces.activeId).name ?? "")
                color: Theme.mutedForeground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
            }

            Flow {
                width: parent.width
                spacing: Theme.spacingLg

                Repeater {
                    model: page.layouts

                    LayoutCard {
                        required property var modelData
                        layout: modelData
                        current: Workspaces.activeId === modelData.id
                        onPicked: {
                            Workspaces.activeId = modelData.id
                            ShellBridge.main.showLayoutFromSettings()
                        }
                    }
                }
            }
        }
    }

    SettingsRow {
        stacked: true
        available: page.severalTimelines
        title: qsTr("Layout of each timeline")
        searchId: "layout-timelines"
        description: qsTr("Every timeline in this project and the layout it opens with.")
        keywords: "timelines project each separate different layout apply all"
        query: page.query

        Column {
            width: parent.width
            spacing: Theme.spacingMd

            Repeater {
                model: page.timelines

                Row {
                    id: line
                    required property var modelData
                    width: parent.width
                    spacing: Theme.spacingLg

                    Text {
                        width: parent.width - Theme.c.settingsRow.controlWidth - Theme.spacingLg
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: line.modelData.name + (line.modelData.active ? qsTr("  (open)") : "")
                        color: Theme.foreground
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeSm
                    }

                    ThemedComboBox {
                        width: Theme.c.settingsRow.controlWidth
                        textRole: "name"
                        valueRole: "id"
                        model: page.layouts
                        // A timeline last used in another workspace (Color, say) shows that one's name.
                        displayText: currentIndex >= 0 ? currentText
                                   : (line.modelData.layout ? page.layoutName(line.modelData.layout) : qsTr("Not set"))
                        currentIndex: page.layoutIndex(line.modelData.active ? Workspaces.activeId
                                                                             : line.modelData.layout)
                        onActivated: {
                            const id = page.layouts[currentIndex].id
                            if (line.modelData.active)
                                Workspaces.activeId = id
                            else
                                EditorState.workspaces.setLayoutOf(line.modelData.id, id)
                        }
                    }
                }
            }

            ThemedButton {
                variant: "secondary"
                text: qsTr("Use the open layout for every timeline")
                tooltip: qsTr("Gives all timelines in this project the layout that is on screen now")
                onClicked: EditorState.workspaces.rememberLayoutForAll(Workspaces.activeId)
            }
        }
    }

    SettingsRow {
        title: qsTr("Your own layouts")
        searchId: "layout-custom"
        description: qsTr("Move, split and dock panels yourself, or arrange them across several windows. Built-in layouts keep a copy of the original, so Reset brings them back.")
        keywords: "workspace designer custom create arrange dock split window monitor"
        query: page.query

        ThemedButton {
            variant: "secondary"
            text: qsTr("Open Workspaces")
            onClicked: ShellBridge.main.openSettings("workspaces")
        }
    }
}
