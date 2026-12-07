import QtQuick
import Drift

// Tab strip switching between the main timeline and the opened composite clips.
// Hidden while only Main is open.
//
// Dafin: with two or more workspaces (EditorState.workspaces), each workspace is a tab here in
// place of "Main", one click away (the open one's composite tabs follow it), and + opens a new
// empty workspace. Ctrl+PgUp / Ctrl+PgDown step through them from the keyboard.
ListView {
    id: strip

    property Item leftGroup
    property Item rightGroup

    // Sits between the two toolbar button groups. Prefer dead centre, but slide aside
    // to stay clear of them and shrink (scrolling) when the gap is tight.
    // leftGroup is stretched up to rightGroup so it can clip, so its buttons
    // end at implicitWidth, not width.
    // Worked out left-to-right and flipped at the end: an explicit x is not
    // mirrored along with the anchors that swap the two groups under RTL.
    readonly property real gapStart: Theme.spacingLg
                                     + Math.min(leftGroup.implicitWidth, leftGroup.width) + 12
    readonly property real gapEnd: parent.width - Theme.spacingLg - rightGroup.width - 12
    readonly property real ltrX: Math.max(gapStart, Math.min((parent.width - width) / 2,
                                                              gapEnd - width))

    x: Qt.application.layoutDirection === Qt.RightToLeft ? parent.width - ltrX - width : ltrX
    anchors.verticalCenter: parent.verticalCenter
    readonly property bool showWorkspaces: EditorState.workspaces.count > 1
    visible: (EditorState.sequenceTabs.length > 0 || showWorkspaces) && gapEnd - gapStart >= 96
    width: Math.min(contentWidth, Math.max(0, gapEnd - gapStart))
    height: Math.min(Theme.controlHeightSm, parent.height - Theme.spacingXs * 2)
    orientation: ListView.Horizontal
    layoutDirection: Qt.application.layoutDirection
    spacing: Theme.spacingXs
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    interactive: contentWidth > width

    // Workspace tabs carry `workspaceId`; composite tabs their sequence `id` (Main: "").
    model: {
        const composites = EditorState.sequenceTabs
        if (!showWorkspaces)
            return [{ id: "", name: qsTr("Main") }].concat(composites)
        const tabs = []
        const list = EditorState.workspaces.workspaces
        for (var i = 0; i < list.length; i++) {
            tabs.push({ id: "", name: list[i].name, workspaceId: list[i].id,
                        workspaceActive: list[i].active === true, render: list[i].render === true,
                        unsaved: list[i].unsaved === true })
            if (list[i].active === true) {
                for (var j = 0; j < composites.length; j++)
                    tabs.push(composites[j])
            }
        }
        return tabs
    }

    function syncCurrent() {
        const tabs = strip.model
        for (var i = 0; i < tabs.length; i++) {
            const isWorkspace = tabs[i].workspaceId !== undefined
            if ((isWorkspace && tabs[i].workspaceActive && EditorState.activeSequenceId === "")
                    || (!isWorkspace && tabs[i].id === EditorState.activeSequenceId
                        && (tabs[i].id !== "" || !strip.showWorkspaces))) {
                strip.currentIndex = i
                return
            }
        }
    }

    onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
    onModelChanged: Qt.callLater(syncCurrent)

    Connections {
        target: EditorState
        function onSequenceTabsChanged() { strip.syncCurrent() }
    }

    // + : a new empty workspace, opened at once.
    footer: Item {
        width: strip.showWorkspaces ? addWorkspace.width + Theme.spacingXs : 0
        height: strip.height
        visible: strip.showWorkspaces

        Rectangle {
            id: addWorkspace
            x: Theme.spacingXs
            width: height
            height: parent.height
            radius: Theme.c.timelineSequenceTabs.radius
            color: addMouse.containsMouse ? Theme.c.timelineSequenceTabs.backgroundHover : "transparent"

            IconGlyph {
                anchors.centerIn: parent
                glyph: Theme.icons.plus
                iconSize: 14
                iconColor: Theme.c.timelineSequenceTabs.icon
            }
            MouseArea {
                id: addMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                // After this click has been drawn, so the button answers at once.
                onClicked: Qt.callLater(() => EditorState.workspaces.addEmpty())
            }
            // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
            // panel and most never show. visible is bound after creation so the reveal delay still applies.
            Loader {
                id: tipLoader
                visible: false
                readonly property bool want: addMouse.containsMouse
                property bool made: false
                onWantChanged: if (want) made = true
                active: made || want
                sourceComponent: Component {
                    ThemedToolTip {
                        parent: tipLoader.parent
                        text: qsTr("New empty workspace")
                        Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
                    }
                }
            }
        }
    }

    delegate: Rectangle {
        id: tab

        required property var modelData
        required property int index
        readonly property bool isWorkspace: modelData.workspaceId !== undefined
        readonly property bool isMain: modelData.id === ""
        readonly property bool active: isWorkspace
                                       ? modelData.workspaceActive && EditorState.activeSequenceId === ""
                                       : EditorState.activeSequenceId === modelData.id

        width: Math.min(tabRow.implicitWidth + Theme.spacingMd * 2, 200)
        height: strip.height
        radius: Theme.c.timelineSequenceTabs.radius
        color: active ? Theme.c.timelineSequenceTabs.backgroundActive
                      : (tabMouse.containsMouse ? Theme.c.timelineSequenceTabs.backgroundHover : "transparent")

        Row {
            id: tabRow
            anchors.verticalCenter: parent.verticalCenter
            x: Theme.spacingMd
            spacing: Theme.spacingXs

            IconGlyph {
                glyph: tab.isMain ? Theme.icons.film : Theme.icons.layers
                // A workspace's tab is dimmer while one of its composites is open in front of it.
                opacity: tab.isWorkspace && !tab.modelData.workspaceActive ? 0.6 : 1
                iconSize: 14
                iconColor: Theme.c.timelineSequenceTabs.icon
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                text: tab.modelData.name
                color: tab.active ? Theme.c.timelineSequenceTabs.foregroundActive
                                  : Theme.c.timelineSequenceTabs.foreground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
                elide: Text.ElideRight
                width: Math.min(implicitWidth, tab.isMain ? 120 : 120 - closeButton.width)
                anchors.verticalCenter: parent.verticalCenter
            }
            Item {
                id: closeButton
                visible: !tab.isMain
                width: tab.isMain ? 0 : (Theme.touchInput ? 28 : 18)
                height: tab.height
                anchors.verticalCenter: parent.verticalCenter

                IconGlyph {
                    anchors.centerIn: parent
                    glyph: Theme.icons.x
                    iconSize: 12
                    iconColor: Theme.c.timelineSequenceTabs.icon
                    opacity: closeMouse.containsMouse ? 1 : 0.7
                }
                MouseArea {
                    id: closeMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: EditorState.closeSequenceTab(tab.modelData.id)
                }
            }
        }

        MouseArea {
            id: tabMouse
            anchors.fill: parent
            z: -1
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                if (tab.isWorkspace && !tab.modelData.workspaceActive) {
                    const id = tab.modelData.workspaceId
                    strip.currentIndex = tab.index
                    // After this click has been drawn: the tab lights up first, then the
                    // timeline swaps, instead of the click seeming to do nothing for a moment.
                    Qt.callLater(() => EditorState.workspaces.switchTo(id))
                } else {
                    EditorState.openSequence(tab.modelData.id)
                }
            }
        }

        // A workspace with edits not saved yet.
        Rectangle {
            visible: tab.isWorkspace && tab.modelData.unsaved === true
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 3
            width: 5
            height: 5
            radius: 2.5
            color: Theme.warning
        }

        // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
        // panel and most never show. visible is bound after creation so the reveal delay still applies.
        Loader {
            id: tipLoader2
            visible: false
            readonly property bool want: tabMouse.containsMouse && !closeMouse.containsMouse
            property bool made: false
            onWantChanged: if (want) made = true
            active: made || want
            sourceComponent: Component {
                ThemedToolTip {
                    parent: tipLoader2.parent
                    text: tab.isWorkspace
                          ? qsTr("Workspace “%1” (Ctrl+PgUp / Ctrl+PgDown to switch)").arg(tab.modelData.name)
                          : tab.modelData.name
                    Component.onCompleted: visible = Qt.binding(() => tipLoader2.want)
                }
            }
        }
    }
}
