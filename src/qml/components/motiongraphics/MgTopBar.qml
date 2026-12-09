pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: the Motion Graphics workspace's top bar (docs/motion-graphics-workspace.md). Workspace tabs
// (Edit, Color, Audio, Motion Graphics: the existing panel layouts of WorkspaceStore), the graphic's name
// with "Unsaved changes", Undo/Redo (the workspace's own history: it never reaches the main timeline),
// Simple | Pro, Close, and the primary "Save to Media". Under it, without dialogs: the one-time question
// "Update all N uses?", a refusal in words, and the four-step first-run tips.
Rectangle {
    id: root

    readonly property var mg: EditorState.motionGraphics
    // Close on a new graphic that was never saved asks first (inline), so nothing is lost by a click.
    property bool confirmClose: false

    implicitHeight: col.implicitHeight
    color: Theme.panelBackground

    function leaveTo(layoutId) {
        if (root.mg.open && !root.mg.editsClip && root.mg.dirty) {
            root.confirmClose = true
            return
        }
        if (root.mg.open)
            root.mg.close(true)
        Workspaces.activeId = layoutId
    }

    ColumnLayout {
        id: col
        anchors.left: parent.left
        anchors.right: parent.right
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 44
            Layout.leftMargin: Theme.spacingMd
            Layout.rightMargin: Theme.spacingMd
            spacing: Theme.spacingSm

            // ----- workspace tabs -----
            Repeater {
                model: [
                    { id: "edit", label: qsTr("Edit"), layout: root.mg.previousLayout && root.mg.previousLayout !== "motion-graphics" ? root.mg.previousLayout : "filmora" },
                    { id: "color", label: qsTr("Color"), layout: "color" },
                    { id: "audio", label: qsTr("Audio"), layout: "audio" },
                    { id: "mg", label: qsTr("Motion Graphics"), layout: "motion-graphics" }
                ]
                delegate: ThemedChip {
                    required property var modelData
                    objectName: "mgTab_" + modelData.id
                    text: modelData.label
                    selected: modelData.id === "mg"
                    variant: modelData.id === "mg" ? "primary" : "outline"
                    tooltip: modelData.id === "mg" ? qsTr("You are here: make and edit motion graphics.")
                                                   : qsTr("Go back to the %1 layout. Your graphic stays as it is.").arg(modelData.label)
                    onClicked: if (modelData.id !== "mg") root.leaveTo(modelData.layout)
                }
            }

            Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 22; color: Theme.panelBorder }

            // ----- the graphic's name -----
            ThemedLabel {
                objectName: "mgName"
                Layout.maximumWidth: 260
                elide: Text.ElideRight
                size: "base"
                tone: "default"
                font.weight: Font.DemiBold
                text: root.mg.open ? (root.mg.name || qsTr("Untitled graphic")) : qsTr("No graphic open")
            }
            Rectangle {
                objectName: "mgUnsavedChip"
                visible: root.mg.open && root.mg.dirty
                Layout.preferredHeight: 22
                Layout.preferredWidth: unsavedText.implicitWidth + 16
                radius: height / 2
                color: Qt.rgba(Theme.warning.r, Theme.warning.g, Theme.warning.b, 0.18)
                ThemedLabel { id: unsavedText; anchors.centerIn: parent; color: Theme.warning; text: qsTr("Unsaved changes") }
            }

            Item { Layout.fillWidth: true }

            IconButton {
                glyph: Theme.icons.undo
                enabled: root.mg.open && EditorState.undoAvailable
                tooltip: qsTr("Undo (Ctrl+Z). Only changes made here; the main timeline is not touched.")
                onClicked: EditorState.undo()
            }
            IconButton {
                glyph: Theme.icons.redo
                enabled: root.mg.open && EditorState.redoAvailable
                tooltip: qsTr("Redo (Ctrl+Shift+Z).")
                onClicked: EditorState.redo()
            }

            // ----- Simple | Pro -----
            Row {
                objectName: "mgModeSwitch"
                spacing: 0
                Repeater {
                    model: [{ id: "simple", label: qsTr("Simple") }, { id: "pro", label: qsTr("Pro") }]
                    delegate: ThemedToggleButton {
                        required property var modelData
                        text: modelData.label
                        checked: root.mg.mode === modelData.id
                        tooltip: modelData.id === "simple"
                                 ? qsTr("Simple: the main controls only. Good for most graphics.")
                                 : qsTr("Pro: also the graph editor, motion formulas and every camera setting.")
                        onClicked: root.mg.mode = modelData.id
                    }
                }
            }

            ThemedButton {
                objectName: "mgClose"
                visible: root.mg.open
                variant: "ghost"
                text: root.mg.editsClip ? qsTr("Done") : qsTr("Close")
                tooltip: root.mg.editsClip ? qsTr("Back to the timeline. Your changes go into this clip only.")
                                           : qsTr("Back to the timeline.")
                onClicked: root.leaveTo(root.mg.previousLayout && root.mg.previousLayout !== "motion-graphics" ? root.mg.previousLayout : "filmora")
            }
            ThemedButton {
                objectName: "mgSaveToMedia"
                variant: "primary"
                glyph: Theme.icons.save
                enabled: root.mg.open
                text: qsTr("Save to Media")
                tooltip: root.mg.assetId ? qsTr("Saves this graphic in Media › Motion Graphics as a new version of itself.")
                                         : qsTr("Saves this graphic in Media › Motion Graphics, ready to drag onto any timeline.")
                onClicked: root.mg.saveToMedia()
            }
        }

        // ----- one-line notices, never a dialog -----
        Rectangle {
            objectName: "mgUsesPrompt"
            visible: root.mg.pendingUses > 0
            Layout.fillWidth: true
            Layout.preferredHeight: 36
            color: Theme.raisedBackground
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.spacingMd
                anchors.rightMargin: Theme.spacingMd
                ThemedLabel {
                    Layout.fillWidth: true
                    tone: "default"
                    text: qsTr("Saved. This graphic is used %n more time(s) on your timelines. Update all %n?", "", root.mg.pendingUses)
                }
                ThemedButton { variant: "primary"; text: qsTr("Update all %1").arg(root.mg.pendingUses); onClicked: root.mg.updateAllUses() }
                ThemedButton { variant: "ghost"; text: qsTr("Only this one"); tooltip: qsTr("The other clips keep the version they have."); onClicked: root.mg.dismissUsesPrompt() }
            }
        }
        Rectangle {
            visible: root.confirmClose
            Layout.fillWidth: true
            Layout.preferredHeight: 36
            color: Theme.raisedBackground
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.spacingMd
                anchors.rightMargin: Theme.spacingMd
                ThemedLabel { Layout.fillWidth: true; tone: "default"; text: qsTr("This graphic is not saved yet. Save it to Media before closing?") }
                ThemedButton {
                    variant: "primary"
                    text: qsTr("Save and close")
                    onClicked: {
                        if (root.mg.saveToMedia().ok) {
                            root.confirmClose = false
                            root.mg.close(true)
                            Workspaces.activeId = root.mg.previousLayout && root.mg.previousLayout !== "motion-graphics" ? root.mg.previousLayout : "filmora"
                        }
                    }
                }
                ThemedButton { variant: "ghost"; text: qsTr("Close without saving"); onClicked: { root.confirmClose = false; root.mg.close(false) } }
                ThemedButton { variant: "ghost"; text: qsTr("Keep editing"); onClicked: root.confirmClose = false }
            }
        }
        ThemedLabel {
            visible: root.mg.lastError !== ""
            Layout.fillWidth: true
            Layout.leftMargin: Theme.spacingMd
            Layout.bottomMargin: Theme.spacingXs
            wrapMode: Text.WordWrap
            color: Theme.destructive
            text: root.mg.lastError
        }
        MgTipStrip {
            visible: root.mg.showTips
            Layout.fillWidth: true
        }
        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.panelBorder }
    }
}
