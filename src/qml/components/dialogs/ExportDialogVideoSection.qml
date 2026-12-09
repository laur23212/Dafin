import QtQuick
import Drift
import QtQuick.Layouts

// ---- Video mode ----
Column {
    id: section
    required property var dialog
    property alias videoCodecCombo: videoCodecCombo
    property alias audioCodecCombo: audioCodecCombo
    property alias audioBitrateCombo: audioBitrateCombo
    property alias presetCombo: presetCombo

    width: parent.width
    spacing: Theme.spacingXl
    visible: dialog.exportMode === "video"
    height: visible ? implicitHeight : 0
    clip: true

    // Filmora-style summary of what will be written, with "Advanced ›" at its right.
    Rectangle {
        width: parent.width
        height: specRow.implicitHeight + Theme.spacingMd * 2
        radius: Theme.radiusMd
        color: "transparent"
        border.width: 1
        border.color: Theme.c.exportDialogVideoSection.icon
        opacity: 0.9

        RowLayout {
            id: specRow
            anchors.fill: parent
            anchors.leftMargin: Theme.spacingLg
            anchors.rightMargin: Theme.spacingLg
            spacing: Theme.spacingLg

            ThemedLabel {
                Layout.fillWidth: true
                size: "sm"
                tone: "default"
                elide: Text.ElideRight
                text: {
                    var parts = []
                    parts.push(dialog.exportSize.width + "×" + dialog.exportSize.height)
                    var fps = dialog.fpsNum > 0 ? Math.round(dialog.fpsNum / Math.max(1, dialog.fpsDen) * 100) / 100
                                                : EditorState.projectFile.projectFps()
                    parts.push(qsTr("%1 fps").arg(fps))
                    parts.push(dialog.currentVideoCodec.label || dialog.videoCodecId)
                    if (dialog.videoLossless)
                        parts.push(qsTr("lossless"))
                    else if (dialog.rateControl === "bitrate")
                        parts.push(qsTr("%1 kbps").arg(dialog.videoBitrateKbps))
                    else
                        parts.push(qsTr("RF %1").arg(dialog.crf))
                    parts.push((dialog.currentAudioCodec.label || dialog.audioCodecId)
                               + (dialog.audioLossless ? "" : " " + qsTr("%1 kbps").arg(dialog.audioBitrateKbps)))
                    if (dialog.videoSupportsHdr && dialog.colorProfile !== "sdr")
                        parts.push(dialog.colorProfile === "hdr10" ? "HDR10" : "HLG")
                    else
                        parts.push("SDR · Rec.709")
                    if (dialog.spatialOn && dialog.formatKeepsSpatial)
                        parts.push(dialog.projection === "180" ? qsTr("180°") : dialog.projection === "360" ? qsTr("360°") : qsTr("VR"))
                    return parts.join("  |  ")
                }
            }

            Row {
                id: advancedHeader
                spacing: Theme.spacingXs

                ThemedLabel {
                    anchors.verticalCenter: parent.verticalCenter
                    size: "sm"
                    color: Theme.c.themedChip.primaryBackground
                    text: qsTr("Advanced")
                }

                IconGlyph {
                    anchors.verticalCenter: parent.verticalCenter
                    glyph: Theme.icons.chevronRight
                    iconSize: Theme.iconSizeSm
                    iconColor: Theme.c.themedChip.primaryBackground
                    rotation: dialog.advancedOpen ? 90 : 0
                    Behavior on rotation {
                        NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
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
        }
    }

    // Dafin: the GPU Acceleration switch replaces the one-line "Hardware-accelerated export" note.
    ExportDialogGpuToggle {
        dialog: section.dialog
    }

    ThemedLabel {
        width: parent.width
        size: "sm"
        visible: dialog.currentVideoCodec && dialog.currentVideoCodec.hardware && !dialog.gpuSwitchAvailable
        height: visible ? implicitHeight : 0
        text: qsTr("Hardware-accelerated export: %1").arg(dialog.currentVideoCodec.label || "")
    }

    // 360° / 180° / VR tags (Local tab).
    ExportDialogSpatialSection {
        dialog: section.dialog
    }

    Column {
        width: parent.width
        spacing: Theme.spacingXl
        visible: dialog.advancedOpen
        height: visible ? implicitHeight : 0
        clip: true

        Column {
            width: parent.width
            spacing: Theme.spacingSm

            ThemedLabel {
                text: qsTr("Video encoder (override)")
                size: "sm"
            }

            ThemedLabel {
                width: parent.width
                size: "sm"
                wrapMode: Text.WordWrap
                text: qsTr("Dafin chooses the encoder for the format: H.264 for MP4, on the GPU when GPU Acceleration is on. Change this only if you need another codec; the list shows what %1 can hold.").arg(dialog.currentFormat ? dialog.currentFormat.label : "")
            }

            ThemedComboBox {
                id: videoCodecCombo
                width: parent.width
                textRole: "label"
                valueRole: "id"
                model: dialog.formatVideoCodecs
                onActivated: function (index) {
                    var item = dialog.formatVideoCodecs[index]
                    if (!item || !item.available) {
                        currentIndex = Math.max(0, indexOfValue(dialog.videoCodecId))
                        return
                    }
                    dialog.videoCodecId = item.id
                    dialog.applyVideoCodecDefaults(item)
                    dialog.refreshCodecMeta()
                    dialog.syncComboIndices()
                }
            }

            ThemedLabel {
                width: parent.width
                visible: dialog.videoHasAlpha
                wrapMode: Text.WordWrap
                text: qsTr("Keeps a transparent canvas. Set the project background to Transparent so holes stay empty.")
            }
        }

        // Dafin: opt-in HDR tagging, only for the 10/12-bit software encoders that can carry it.
        Column {
            width: parent.width
            spacing: Theme.spacingSm
            visible: dialog.videoSupportsHdr

            ThemedLabel {
                text: qsTr("Colour")
                size: "sm"
            }

            ThemedComboBox {
                id: colorProfileCombo
                width: parent.width
                textRole: "label"
                valueRole: "id"
                model: [
                    { id: "sdr", label: qsTr("SDR (Rec.709) — default") },
                    { id: "hdr10", label: qsTr("HDR10 (PQ, Rec.2020)") },
                    { id: "hlg", label: qsTr("HLG (Rec.2020)") }
                ]
                currentIndex: Math.max(0, indexOfValue(dialog.colorProfile))
                onActivated: function (index) { dialog.colorProfile = currentValue }
            }

            ThemedLabel {
                width: parent.width
                visible: dialog.colorProfile !== "sdr"
                wrapMode: Text.WordWrap
                text: qsTr("The SDR picture is placed in an HDR file at the standard reference white (203 nits), so it plays at the right brightness on HDR screens. It does not add HDR highlights.")
            }
        }

        Column {
            width: parent.width
            spacing: Theme.spacingMd
            visible: !dialog.videoLossless

            Row {
                spacing: Theme.spacingMd

                ThemedToggleButton {
                    text: qsTr("Constant Quality")
                    checked: dialog.rateControl === "crf"
                    enabled: dialog.videoSupportsCrf
                    onClicked: {
                        if (dialog.videoSupportsCrf)
                            dialog.rateControl = "crf"
                    }
                }

                ThemedToggleButton {
                    text: qsTr("Bitrate")
                    checked: dialog.rateControl === "bitrate"
                    enabled: dialog.videoSupportsBitrate
                    onClicked: {
                        if (dialog.videoSupportsBitrate)
                            dialog.rateControl = "bitrate"
                    }
                }
            }

            Column {
                width: parent.width
                spacing: Theme.spacingSm
                visible: dialog.rateControl === "crf" && dialog.videoSupportsCrf

                Row {
                    width: parent.width
                    ThemedLabel {
                        text: qsTr("RF %1").arg(dialog.crf)
                        size: "sm"
                    }
                }

                ThemedSlider {
                    width: parent.width
                    label: qsTr("Quality (RF)")
                    // H.264 High profile rejects lossless RF 0; RF 1 is its
                    // highest compatible quality setting.
                    from: dialog.videoCodecId === "h264" ? 1 : 0
                    to: 51
                    stepSize: 1
                    value: dialog.crf
                    valueFormatter: function (v) { return qsTr("RF %1").arg(Math.round(v)) }
                    onMoved: dialog.crf = Math.round(value)
                }

                RowLayout {
                    width: parent.width

                    ThemedLabel {
                        text: qsTr("Higher quality")
                        size: "xs"
                    }

                    Item { Layout.fillWidth: true }

                    ThemedLabel {
                        text: qsTr("Lower quality")
                        size: "xs"
                    }
                }
            }

            RowLayout {
                width: parent.width
                spacing: Theme.spacingMd
                visible: dialog.rateControl === "bitrate" && dialog.videoSupportsBitrate

                ThemedLabel {
                    text: qsTr("Bitrate (kbps)")
                    size: "sm"
                }

                ThemedNumberField {
                    Layout.preferredWidth: 120
                    from: 100
                    to: 100000
                    step: 100
                    unit: qsTr("kbps")
                    value: dialog.videoBitrateKbps
                    onEdited: function (v) { dialog.videoBitrateKbps = Math.round(v) }
                }
            }
        }

        Column {
            width: parent.width
            spacing: Theme.spacingSm
            visible: dialog.videoSupportsPreset && dialog.videoPresetList.length > 0

            ThemedLabel {
                text: qsTr("Preset")
                size: "sm"
            }

            ThemedComboBox {
                id: presetCombo
                width: parent.width
                model: dialog.videoPresetList
                onActivated: function (index) {
                    if (index >= 0 && index < dialog.videoPresetList.length)
                        dialog.videoPreset = dialog.videoPresetList[index]
                }
            }
        }

        GridLayout {
            width: parent.width
            columns: 2
            columnSpacing: Theme.spacingLg
            rowSpacing: Theme.spacingSm

            ThemedLabel {
                text: qsTr("Audio encoder")
                size: "sm"
                Layout.fillWidth: true
            }

            ThemedLabel {
                text: qsTr("Bitrate")
                size: "sm"
                Layout.fillWidth: true
                visible: !dialog.audioLossless
            }

            ThemedComboBox {
                id: audioCodecCombo
                Layout.fillWidth: true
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
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSm
                visible: !dialog.audioLossless

                ThemedComboBox {
                    id: audioBitrateCombo
                    Layout.fillWidth: true
                    textRole: "label"
                    valueRole: "value"
                    model: dialog.audioBitrateModel
                    onActivated: function (index) {
                        var item = dialog.audioBitrateModel[index]
                        if (!item)
                            return
                        dialog.applyAudioBitrateChoice(item.value)
                        if (dialog.audioOnlyBitrateCombo)
                            dialog.audioOnlyBitrateCombo.currentIndex = currentIndex
                    }
                }

                ThemedNumberField {
                    Layout.fillWidth: true
                    visible: dialog.audioBitrateChoice === "custom"
                    from: 32
                    to: 512
                    step: 16
                    unit: qsTr("kbps")
                    value: dialog.audioBitrateKbps
                    onEdited: function (v) { dialog.audioBitrateKbps = Math.round(v) }
                }
            }
        }
    }
    }
