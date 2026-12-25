pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Drift

// Dafin: Filmora's Video Scopes. A header (title, pop-out, layout, hide) over one to four scopes;
// each scope has a menu to pick its type (Parade, Waveform, Vectorscope, Histogram, or the Color
// Warper, which changes the selected clip) and its channels (the vectorscope has its skin-tone
// indicator instead). Drawn from the preview's frames by
// ScopesController as image://color/scope/slot<i>.
Rectangle {
    id: root

    required property var scopeState
    property bool floating: false
    // True while shown: only then are the preview's frames analysed.
    property bool active: false

    signal popOutRequested()
    signal closeRequested()

    readonly property var scopes: EditorState.color.scopes
    readonly property var kindLabels: ({
        "parade": qsTr("Parade"),
        "waveform": qsTr("Waveform"),
        "vectorscope": qsTr("Vectorscope"),
        "histogram": qsTr("Histogram"),
        "warper": qsTr("Color Warper")
    })
    readonly property var layoutChoices: [
        { id: "one", label: qsTr("1 scope") },
        { id: "two", label: qsTr("2 scopes") },
        { id: "grid", label: qsTr("4 scopes, 2 × 2") },
        { id: "row", label: qsTr("4 scopes, in a row") }
    ]

    function channelChoices(kind) {
        switch (kind) {
        case "parade":
            return [{ id: "rgb", label: "RGB" }, { id: "yrgb", label: "YRGB" }, { id: "ycbcr", label: "YCbCr" }]
        case "waveform":
            return [{ id: "y", label: "Y" }, { id: "cbcr", label: "CbCr" }, { id: "rgb", label: "RGB" },
                    { id: "red", label: qsTr("Red") }, { id: "green", label: qsTr("Green") },
                    { id: "blue", label: qsTr("Blue") }]
        case "histogram":
            return [{ id: "rgb", label: "RGB" }, { id: "yrgb", label: "YRGB" }]
        default:
            return []
        }
    }
    function defaultChannels(kind) {
        const choices = channelChoices(kind)
        return choices.length > 0 ? choices[0].id : "rgb"
    }

    color: Theme.c.panelFrame.background

    // Hold the preview's frames only while shown.
    property bool held: false
    function syncHeld() {
        if (root.active && !root.held) {
            root.scopes.acquireVideo()
            root.held = true
        } else if (!root.active && root.held) {
            root.scopes.releaseVideo()
            root.held = false
        }
    }
    onActiveChanged: syncHeld()
    Component.onCompleted: syncHeld()
    Component.onDestruction: {
        if (root.held)
            root.scopes.releaseVideo()
    }
    Binding {
        target: root.scopes
        property: "videoSlots"
        value: root.scopeState.slots.slice(0, root.scopeState.count)
        when: root.active
        restoreMode: Binding.RestoreNone
    }

    ThemedContextMenu {
        id: layoutMenu
        Instantiator {
            model: root.layoutChoices
            delegate: ThemedMenuItem {
                required property var modelData
                text: modelData.label
                icon.name: root.scopeState.layout === modelData.id ? Theme.icons.check : ""
                onTriggered: root.scopeState.layout = modelData.id
            }
            onObjectAdded: (at, object) => layoutMenu.insertItem(at, object)
            onObjectRemoved: (at, object) => layoutMenu.removeItem(object)
        }
    }

    Item {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.spacingLg
        anchors.rightMargin: Theme.spacingMd
        height: Theme.controlHeight

        Text {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Video Scopes")
            color: Theme.c.scopes.label
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            font.weight: Font.Medium
        }

        Row {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.spacingXs

            IconButton {
                visible: !root.floating
                glyph: Theme.icons.externalLink
                tooltip: qsTr("Open in its own window")
                onClicked: root.popOutRequested()
            }
            IconButton {
                id: layoutButton
                glyph: Theme.icons.layoutGrid
                tooltip: qsTr("Layout")
                onClicked: layoutMenu.popup(layoutButton, 0, layoutButton.height)
            }
            IconButton {
                visible: !root.floating
                glyph: Theme.icons.chevronDown
                tooltip: qsTr("Hide Video Scopes")
                onClicked: root.closeRequested()
            }
        }
    }

    GridLayout {
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.spacingMd
        anchors.rightMargin: Theme.spacingMd
        anchors.bottomMargin: Theme.spacingMd
        columns: root.scopeState.columns
        rowSpacing: Theme.spacingMd
        columnSpacing: Theme.spacingMd

        Repeater {
            model: root.scopeState.count
            delegate: Rectangle {
                id: tile
                required property int index
                readonly property var slot: root.scopeState.slots[index]
                readonly property var channelChoices: root.channelChoices(slot.kind)

                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                Layout.preferredHeight: 1
                Layout.minimumHeight: 40
                radius: Theme.radiusMd
                color: Theme.c.scopes.background
                clip: true

                Loader {
                    anchors.fill: parent
                    anchors.margins: Theme.spacingXs
                    active: tile.slot.kind === "warper"
                    sourceComponent: ColorWarperScope {
                        shown: root.active
                        floating: root.floating
                        menuWidth: picker.width
                        barHeight: picker.height
                    }
                }

                Image {
                    visible: tile.slot.kind !== "warper"
                    anchors.fill: parent
                    anchors.topMargin: picker.height + Theme.spacingXs
                    anchors.leftMargin: Theme.spacingSm
                    anchors.rightMargin: Theme.spacingSm
                    anchors.bottomMargin: Theme.spacingSm
                    source: visible ? "image://color/scope/slot" + tile.index + "?s=" + root.scopes.serial : ""
                    cache: false
                    fillMode: tile.slot.kind === "vectorscope" ? Image.PreserveAspectFit : Image.Stretch
                    smooth: true
                }

                AbstractButton {
                    id: picker
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.margins: Theme.spacingXs
                    height: Theme.controlHeightSm
                    leftPadding: Theme.spacingSm
                    rightPadding: Theme.spacingSm
                    hoverEnabled: true
                    Accessible.name: qsTr("Scope type and channels")
                    onClicked: menu.popup(picker, 0, picker.height)

                    background: Rectangle {
                        radius: Theme.radiusMd
                        color: picker.hovered ? Theme.c.themedMenuItem.backgroundHighlighted : "transparent"
                    }
                    contentItem: Row {
                        spacing: Theme.spacingXs
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: root.kindLabels[tile.slot.kind]
                            color: Theme.c.scopes.label
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeXs
                        }
                        IconGlyph {
                            anchors.verticalCenter: parent.verticalCenter
                            glyph: Theme.icons.chevronDown
                            iconSize: Theme.iconSizeSm
                            iconColor: Theme.c.scopes.label
                        }
                    }
                }

                function pickKind(kind) {
                    root.scopeState.setSlot(tile.index, { kind: kind, channels: root.defaultChannels(kind) })
                }

                ThemedContextMenu {
                    id: menu

                    ThemedMenuItem { text: qsTr("Type"); sectionHeader: true }
                    ThemedMenuItem {
                        text: root.kindLabels["parade"]
                        icon.name: tile.slot.kind === "parade" ? Theme.icons.check : ""
                        onTriggered: tile.pickKind("parade")
                    }
                    ThemedMenuItem {
                        text: root.kindLabels["waveform"]
                        icon.name: tile.slot.kind === "waveform" ? Theme.icons.check : ""
                        onTriggered: tile.pickKind("waveform")
                    }
                    ThemedMenuItem {
                        text: root.kindLabels["vectorscope"]
                        icon.name: tile.slot.kind === "vectorscope" ? Theme.icons.check : ""
                        onTriggered: tile.pickKind("vectorscope")
                    }
                    ThemedMenuItem {
                        text: root.kindLabels["histogram"]
                        icon.name: tile.slot.kind === "histogram" ? Theme.icons.check : ""
                        onTriggered: tile.pickKind("histogram")
                    }
                    ThemedMenuItem {
                        text: root.kindLabels["warper"]
                        icon.name: tile.slot.kind === "warper" ? Theme.icons.check : ""
                        onTriggered: tile.pickKind("warper")
                    }
                    ThemedMenuItem {
                        text: qsTr("Channels")
                        sectionHeader: true
                        visible: tile.channelChoices.length > 0
                    }
                    ThemedMenuItem {
                        text: qsTr("Show")
                        sectionHeader: true
                        visible: tile.slot.kind === "vectorscope"
                    }
                    ThemedMenuItem {
                        text: qsTr("Show Skin Tone Indicator")
                        visible: tile.slot.kind === "vectorscope"
                        icon.name: tile.slot.skin ? Theme.icons.check : ""
                        onTriggered: root.scopeState.setSlot(tile.index, { skin: !tile.slot.skin })
                    }

                    // The channel choices depend on the type, so they are made as the type changes
                    // and slotted in after the "Channels" header (the seventh entry above).
                    Instantiator {
                        model: tile.channelChoices
                        delegate: ThemedMenuItem {
                            required property var modelData
                            text: modelData.label
                            icon.name: tile.slot.channels === modelData.id ? Theme.icons.check : ""
                            onTriggered: root.scopeState.setSlot(tile.index, { channels: modelData.id })
                        }
                        onObjectAdded: (at, object) => menu.insertItem(7 + at, object)
                        onObjectRemoved: (at, object) => menu.removeItem(object)
                    }
                }
            }
        }
    }
}
