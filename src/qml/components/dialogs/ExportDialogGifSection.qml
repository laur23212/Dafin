import QtQuick
import Drift
import QtQuick.Layouts

// ---- GIF mode ----
Column {
    id: section
    required property var dialog
    property alias gifFrameRateCombo: gifFrameRateCombo

    width: parent.width
    spacing: Theme.spacingXl
    visible: dialog.isGifExport
    height: visible ? implicitHeight : 0
    clip: true

    ThemedLabel {
        width: parent.width
        size: "sm"
        text: qsTr("Animated GIF, no sound. Pick a smaller resolution above for a smaller file; mark a work area for a short loop.")
    }

    Column {
        width: parent.width
        spacing: Theme.spacingSm

        ThemedLabel {
            text: qsTr("Frame rate")
        }

        RowLayout {
            width: parent.width
            spacing: Theme.spacingMd

            ThemedComboBox {
                id: gifFrameRateCombo
                Layout.fillWidth: true
                textRole: "label"
                valueRole: "id"
                model: dialog.frameRateModel
                onActivated: function (index) {
                    dialog.applyFrameRateChoice(dialog.frameRateModel[index])
                }
            }

            ThemedNumberField {
                Layout.preferredWidth: 120
                visible: dialog.frameRateCustom
                from: 1
                to: 30
                step: 1
                unit: qsTr("fps")
                value: dialog.fpsNum > 0 ? dialog.fpsNum : 15
                onEdited: function (v) {
                    dialog.fpsNum = Math.round(v)
                    dialog.fpsDen = 1
                }
            }
        }

        ThemedLabel {
            width: parent.width
            size: "sm"
            text: qsTr("15 fps is a good default for small file sizes. GIF export is limited to 60 seconds.")
        }
    }
    }
