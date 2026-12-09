import QtQuick
import Drift

// ---- Audio mode ----
Column {
    id: section
    required property var dialog
    property alias audioOnlyCodecCombo: audioOnlyCodecCombo
    property alias tagTitleField: tagTitleField
    property alias tagArtistField: tagArtistField
    property alias tagAlbumField: tagAlbumField
    property alias tagCommentField: tagCommentField

    width: parent.width
    spacing: Theme.spacingXl
    visible: dialog.isAudioOnly && dialog.exportTab === "local"
    height: visible ? implicitHeight : 0
    clip: true

    ThemedLabel {
        width: parent.width
        size: "sm"
        text: qsTr("Saves the timeline's sound only, with no picture.")
    }

    // Only when the format has a choice (WAV: 16-bit or 24-bit).
    Column {
        width: parent.width
        spacing: Theme.spacingSm
        visible: dialog.formatAudioCodecs.length > 1
        height: visible ? implicitHeight : 0

        ThemedLabel {
            text: qsTr("Audio encoding")
            size: "sm"
        }

        ThemedComboBox {
            id: audioOnlyCodecCombo
            width: parent.width
            textRole: "label"
            valueRole: "id"
            model: dialog.formatAudioCodecs
            onActivated: function (index) {
                var item = dialog.formatAudioCodecs[index]
                if (!item || !item.available) {
                    currentIndex = Math.max(0, indexOfValue(dialog.audioCodecId))
                    return
                }
                dialog.audioCodecId = item.id
                dialog.refreshCodecMeta()
                if (dialog.audioCodecCombo)
                    dialog.audioCodecCombo.currentIndex = Math.max(0, dialog.audioCodecCombo.indexOfValue(item.id))
            }
        }
    }

    Item {
        width: parent.width
        height: audioAdvancedHeader.implicitHeight

        Row {
            id: audioAdvancedHeader
            spacing: Theme.spacingSm
            anchors.left: parent.left

            IconGlyph {
                anchors.verticalCenter: parent.verticalCenter
                glyph: Theme.icons.chevronRight
                iconSize: Theme.iconSizeSm
                iconColor: Theme.c.exportDialogAudioSection.icon
                rotation: dialog.advancedOpen ? 90 : 0
                Behavior on rotation {
                    NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
                }
            }

            ThemedLabel {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Advanced")
            }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: dialog.advancedOpen = !dialog.advancedOpen
        }

        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Advanced")
        Accessible.checkable: true
        Accessible.checked: dialog.advancedOpen
        Accessible.onPressAction: dialog.advancedOpen = !dialog.advancedOpen
    }

    Column {
        width: parent.width
        spacing: Theme.spacingLg
        visible: dialog.advancedOpen
        height: visible ? implicitHeight : 0
        clip: true

        ThemedLabel {
            text: qsTr("Tags")
            size: "sm"
        }

        Column {
            width: parent.width
            spacing: Theme.spacingSm

            ThemedLabel {
                text: qsTr("Title")
                size: "xs"
            }
            ThemedTextField {
                id: tagTitleField
                width: parent.width
            }
        }

        Column {
            width: parent.width
            spacing: Theme.spacingSm

            ThemedLabel {
                text: qsTr("Artist")
                size: "xs"
            }
            ThemedTextField {
                id: tagArtistField
                width: parent.width
            }
        }

        Column {
            width: parent.width
            spacing: Theme.spacingSm

            ThemedLabel {
                text: qsTr("Album")
                size: "xs"
            }
            ThemedTextField {
                id: tagAlbumField
                width: parent.width
            }
        }

        Column {
            width: parent.width
            spacing: Theme.spacingSm

            ThemedLabel {
                text: qsTr("Comment")
                size: "xs"
            }
            ThemedTextArea {
                id: tagCommentField
                width: parent.width
                height: 96
            }
        }
    }
    }
