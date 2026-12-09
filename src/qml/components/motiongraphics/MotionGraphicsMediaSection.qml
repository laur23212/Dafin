pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: Media › Motion Graphics (docs/motion-graphics-workspace.md). "+ New Motion Graphic", then the saved
// graphics, newest first: a thumbnail that plays its preview strip on hover, the name (double-click or F2 to
// rename in place), "Just saved" on the one saved last. Drag one onto the timeline (or click it) for one
// Scene clip; stretching it keeps the entrance at the start and the exit at the end. Empty state says what
// to do.
Item {
    id: root
    objectName: "mgMediaSection"

    readonly property var mg: EditorState.motionGraphics
    property bool creating: false
    property string renaming: ""

    Flickable {
        anchors.fill: parent
        clip: true
        contentHeight: col.height + Theme.spacingLg
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: col
            x: Theme.spacingMd
            y: Theme.spacingSm
            width: parent.width - 2 * Theme.spacingMd
            spacing: Theme.spacingMd

            ThemedButton {
                objectName: "mgNewFromMedia"
                Layout.fillWidth: true
                variant: "primary"
                glyph: Theme.icons.plus
                text: qsTr("New Motion Graphic")
                tooltip: qsTr("Start from a preset in the Motion Graphics workspace. Only the length and shape are asked.")
                onClicked: root.creating = !root.creating
            }
            MgNewGraphicCard {
                visible: root.creating
                Layout.fillWidth: true
                onCreated: root.creating = false
            }

            ThemedLabel {
                objectName: "mgMediaEmpty"
                visible: root.mg.assets.length === 0 && !root.creating
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("No motion graphics yet. Make one with “New Motion Graphic”, then press “Save to Media” in the workspace. It will wait here, ready to drag onto any timeline.")
            }

            Flow {
                Layout.fillWidth: true
                spacing: Theme.assetCardGap
                Repeater {
                    model: root.mg.assets
                    delegate: Rectangle {
                        id: card
                        required property var modelData
                        objectName: "mgAsset_" + modelData.id
                        width: Theme.assetCardWidth
                        height: thumb.height + nameBox.height + 8
                        radius: Theme.radiusSm
                        color: Theme.raisedBackground
                        border.width: modelData.justSaved ? 1 : 0
                        border.color: Theme.accent
                        activeFocusOnTab: true
                        Keys.onPressed: (e) => {
                            if (e.key === Qt.Key_F2) { root.renaming = modelData.id; e.accepted = true }
                            else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { root.mg.insertAsset(modelData.id, -1, -1); e.accepted = true }
                        }

                        // The thumbnail, or one frame of the hover strip at a time.
                        property int frame: 0
                        Item {
                            id: thumb
                            width: parent.width
                            height: width * 9 / 16
                            clip: true
                            Rectangle { anchors.fill: parent; color: Theme.previewLetterbox; radius: Theme.radiusSm }
                            Image {
                                visible: !drag.hovered || !card.modelData.hasPreview
                                anchors.fill: parent
                                fillMode: Image.PreserveAspectFit
                                source: card.modelData.hasThumbnail ? "file:///" + String(card.modelData.thumbnail).replace(/^\/+/, "") : ""
                                asynchronous: true
                            }
                            Image {
                                id: strip
                                visible: drag.hovered && card.modelData.hasPreview
                                height: parent.height
                                fillMode: Image.PreserveAspectFit
                                x: -card.frame * parent.width
                                width: parent.width * 12
                                source: visible ? "file:///" + String(card.modelData.preview).replace(/^\/+/, "") : ""
                                asynchronous: true
                            }
                            Timer {
                                running: drag.hovered && card.modelData.hasPreview
                                interval: 120
                                repeat: true
                                onTriggered: card.frame = (card.frame + 1) % 12
                                onRunningChanged: if (!running) card.frame = 0
                            }
                            ThemedLabel {
                                visible: !card.modelData.hasThumbnail
                                anchors.centerIn: parent
                                text: qsTr("No preview")
                            }
                            Rectangle {
                                objectName: "mgJustSaved"
                                visible: card.modelData.justSaved
                                anchors.left: parent.left
                                anchors.top: parent.top
                                anchors.margins: 4
                                width: jsText.implicitWidth + 10
                                height: 18
                                radius: 9
                                color: Theme.accent
                                ThemedLabel { id: jsText; anchors.centerIn: parent; color: Theme.accentForeground; text: qsTr("Just saved") }
                            }
                            ThemedLabel {
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.margins: 4
                                text: Number(card.modelData.duration).toFixed(1) + " s"
                            }
                            AssetDragSource {
                                id: drag
                                anchors.fill: parent
                                kind: "motionGraphic"
                                payload: card.modelData.id
                                label: card.modelData.name
                                glyph: Theme.icons.layers
                                onTapped: root.mg.insertAsset(card.modelData.id, -1, -1)
                            }
                        }
                        Item {
                            id: nameBox
                            y: thumb.height + 4
                            x: 6
                            width: parent.width - 12
                            height: 22
                            ThemedLabel {
                                visible: root.renaming !== card.modelData.id
                                anchors.fill: parent
                                elide: Text.ElideRight
                                tone: "default"
                                text: card.modelData.name
                                MouseArea {
                                    anchors.fill: parent
                                    onDoubleClicked: root.renaming = card.modelData.id
                                }
                            }
                            ThemedTextField {
                                objectName: "mgRenameField"
                                visible: root.renaming === card.modelData.id
                                anchors.fill: parent
                                text: card.modelData.name
                                onVisibleChanged: if (visible) { forceActiveFocus(); selectAll() }
                                onAccepted: { root.mg.renameAsset(card.modelData.id, text); root.renaming = "" }
                                Keys.onEscapePressed: root.renaming = ""
                                onActiveFocusChanged: if (!activeFocus && visible) { root.mg.renameAsset(card.modelData.id, text); root.renaming = "" }
                            }
                        }
                    }
                }
            }
            ThemedLabel {
                visible: root.mg.assets.length > 0
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Drag a graphic onto the timeline, or click it to add it at the playhead. Double-click a name to rename it.")
            }
        }
    }
}
