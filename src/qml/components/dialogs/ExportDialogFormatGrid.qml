import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: the Local tab's main choices in a two-column grid, as in Filmora's Export window:
//   Format      | Resolution
//   Frame rate  | Quality
//   Audio encoder | Audio quality
// Format lists every container Dafin can write (MP4, MOV, MKV, WebM, AVI, M4V, WMV, MPG, TS, 3GP,
// OGV, GIF, MP3, WAV, M4A, FLAC, OGG, AIFF, AC3, WMA); picking an audio one hides the picture
// settings. Resolution lists the standard sizes with their names (1920×1080 (Full HD · 1080p),
// 3840×2160 (4K UHD · 2160p)...) and Custom.
Column {
    id: grid
    required property var dialog
    property alias formatCombo: formatCombo
    property alias resolutionCombo: resolutionCombo
    property alias frameRateCombo: frameRateCombo
    property alias audioOnlyBitrateCombo: audioOnlyBitrateCombo
    property alias audioCodecCombo: audioCodecCombo
    property alias audioBitrateCombo: audioBitrateCombo

    width: parent.width
    spacing: Theme.spacingSm
    visible: dialog.exportTab === "local"
    height: visible ? implicitHeight : 0
    clip: true

    GridLayout {
        width: parent.width
        columns: 2
        columnSpacing: Theme.spacingXl
        rowSpacing: Theme.spacingSm

        // ---- row 1: labels
        ThemedLabel {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            text: qsTr("Format")
        }
        ThemedLabel {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            text: grid.dialog.isAudioOnly ? qsTr("Audio quality") : qsTr("Resolution")
        }

        // ---- row 1: controls
        ThemedComboBox {
            id: formatCombo
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            textRole: "label"
            valueRole: "id"
            model: grid.dialog.formats
            tooltip: qsTr("The kind of file: MP4 plays almost everywhere")
            onActivated: function (index) {
                var item = grid.dialog.formats[index]
                if (!item || !item.available) {
                    currentIndex = Math.max(0, indexOfValue(grid.dialog.formatId))
                    return
                }
                grid.dialog.applyFormat(item.id)
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            implicitHeight: resolutionCombo.implicitHeight

            ThemedComboBox {
                id: resolutionCombo
                width: parent.width
                visible: !grid.dialog.isAudioOnly
                textRole: "label"
                valueRole: "id"
                model: grid.dialog.resolutionModel
                tooltip: qsTr("The picture keeps the project's shape; only its size changes")
                onActivated: function (index) {
                    var row = grid.dialog.resolutionModel[index]
                    if (row)
                        grid.dialog.applyResolution(row.id)
                }
            }

            // Audio formats: the bitrate takes the Resolution cell (lossless formats say so).
            ThemedComboBox {
                id: audioOnlyBitrateCombo
                width: parent.width
                visible: grid.dialog.isAudioOnly && !grid.dialog.audioLossless
                textRole: "label"
                valueRole: "value"
                model: grid.dialog.audioBitrateModel
                onActivated: function (index) {
                    var item = grid.dialog.audioBitrateModel[index]
                    if (!item)
                        return
                    grid.dialog.applyAudioBitrateChoice(item.value)
                    if (grid.dialog.audioBitrateCombo)
                        grid.dialog.audioBitrateCombo.currentIndex = currentIndex
                }
            }

            ThemedLabel {
                anchors.verticalCenter: parent.verticalCenter
                visible: grid.dialog.isAudioOnly && grid.dialog.audioLossless
                size: "sm"
                text: qsTr("Uncompressed / lossless: no quality loss")
            }
        }

        // ---- row 2 (video): frame rate | quality
        ThemedLabel {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            visible: grid.dialog.isVideoExport
            text: qsTr("Frame rate")
        }
        ThemedLabel {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            visible: grid.dialog.isVideoExport
            text: qsTr("Quality")
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            visible: grid.dialog.isVideoExport
            spacing: Theme.spacingMd

            ThemedComboBox {
                id: frameRateCombo
                Layout.fillWidth: true
                textRole: "label"
                valueRole: "id"
                model: grid.dialog.frameRateModel
                onActivated: function (index) {
                    grid.dialog.applyFrameRateChoice(grid.dialog.frameRateModel[index])
                }
            }

            ThemedNumberField {
                Layout.preferredWidth: 96
                visible: grid.dialog.frameRateCustom
                from: 1
                to: 480
                step: 1
                unit: qsTr("fps")
                value: grid.dialog.fpsNum > 0 ? grid.dialog.fpsNum : EditorState.projectFile.projectFps()
                // Whole numbers only here; every fractional rate worth
                // delivering (23.976 / 29.97 / 59.94) is already a preset.
                onEdited: function (v) {
                    grid.dialog.fpsNum = Math.round(v)
                    grid.dialog.fpsDen = 1
                }
            }
        }

        ExportDialogQualitySection {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            dialog: grid.dialog
            visible: grid.dialog.isVideoExport
        }

        // ---- row 3 (video): audio encoder | audio quality
        ThemedLabel {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            visible: grid.dialog.isVideoExport
            text: qsTr("Audio encoder")
        }
        ThemedLabel {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            visible: grid.dialog.isVideoExport
            text: qsTr("Audio quality")
        }

        ThemedComboBox {
            id: audioCodecCombo
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            visible: grid.dialog.isVideoExport
            textRole: "label"
            valueRole: "id"
            model: grid.dialog.formatAudioCodecs
            onActivated: function (index) {
                var item = grid.dialog.formatAudioCodecs[index]
                if (!item || !item.available) {
                    currentIndex = Math.max(0, indexOfValue(grid.dialog.audioCodecId))
                    return
                }
                grid.dialog.audioCodecId = item.id
                grid.dialog.refreshCodecMeta()
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            implicitHeight: audioBitrateCombo.implicitHeight
            visible: grid.dialog.isVideoExport

            ThemedComboBox {
                id: audioBitrateCombo
                width: parent.width
                visible: !grid.dialog.audioLossless
                textRole: "label"
                valueRole: "value"
                model: grid.dialog.audioBitrateModel
                onActivated: function (index) {
                    var item = grid.dialog.audioBitrateModel[index]
                    if (!item)
                        return
                    grid.dialog.applyAudioBitrateChoice(item.value)
                    if (grid.dialog.audioOnlyBitrateCombo)
                        grid.dialog.audioOnlyBitrateCombo.currentIndex = currentIndex
                }
            }

            ThemedLabel {
                anchors.verticalCenter: parent.verticalCenter
                visible: grid.dialog.audioLossless
                size: "sm"
                text: qsTr("Uncompressed / lossless: no quality loss")
            }
        }
    }

    // Custom size: a height, the width follows the project's shape.
    RowLayout {
        width: parent.width
        spacing: Theme.spacingMd
        visible: !grid.dialog.isAudioOnly && grid.dialog.scaleId === "custom"

        ThemedLabel {
            size: "sm"
            text: qsTr("Custom height")
        }
        ThemedNumberField {
            Layout.preferredWidth: 120
            from: 16
            to: 8640
            step: 2
            unit: qsTr("px")
            value: grid.dialog.customHeight
            onEdited: function (v) { grid.dialog.setCustomHeight(v) }
        }
        ThemedLabel {
            Layout.fillWidth: true
            size: "sm"
            text: qsTr("→ %1×%2 (the width follows the project's shape)")
                  .arg(grid.dialog.exportSize.width).arg(grid.dialog.exportSize.height)
        }
    }

    RowLayout {
        width: parent.width
        spacing: Theme.spacingMd
        visible: (grid.dialog.isVideoExport || grid.dialog.isAudioOnly) && !grid.dialog.audioLossless
                 && grid.dialog.audioBitrateChoice === "custom"

        ThemedLabel {
            size: "sm"
            text: qsTr("Custom audio bitrate")
        }
        ThemedNumberField {
            Layout.preferredWidth: 120
            from: 32
            to: 512
            step: 16
            unit: qsTr("kbps")
            value: grid.dialog.audioBitrateKbps
            onEdited: function (v) { grid.dialog.audioBitrateKbps = Math.round(v) }
        }
        Item { Layout.fillWidth: true }
    }

    ThemedLabel {
        width: parent.width
        size: "sm"
        visible: grid.dialog.isVideoExport && grid.dialog.fpsNum > 0
                 && grid.dialog.fpsNum / Math.max(1, grid.dialog.fpsDen) > EditorState.projectFile.projectFps() + 0.01
        height: visible ? implicitHeight : 0
        wrapMode: Text.WordWrap
        text: qsTr("Above the project's frame rate, slowed clips use the extra frames their footage has; elsewhere frames repeat.")
    }
}
