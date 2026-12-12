import QtQuick
import Drift

// Dafin: how the brush paints — the panel Photoshop calls Brush Settings and Paint calls the brush
// picker, in the inspector beside the preview. It drives MaskingController's session brush, so the
// same settings serve the mask brush (Masking panel and the Video tab's Draw Mask) and the Effects
// panel's brush effects, and the Eraser is the same brush with the paint taken off.
//
// The host keeps its own Brush / Eraser / Fill / Clear row: what those mean differs between a mask
// and an effect, while the brush itself does not.
Column {
    id: panel

    // Shown above the presets, so a card knows which brush it is talking about.
    property string title: qsTr("Brush")
    // The chip strip costs a thumbnail per preset; a narrow card can leave it out.
    property bool showPresets: true
    property bool showPreview: true
    // The options start folded away: someone who only wants a bigger brush never sees them.
    property bool optionsExpanded: false

    readonly property var masking: EditorState.masking
    readonly property bool erasing: masking.brushErase

    spacing: Theme.spacingSm

    // The sample is redrawn by the real painting code, so what the strip shows is what the brush
    // lays down. Redrawing on every pixel of a slider drag would be wasteful, so it waits for the
    // drag to settle.
    property string sampleUri: ""
    function refreshSample() {
        if (!panel.showPreview || previewFrame.width < 1)
            return
        panel.sampleUri = panel.masking.brushSample(Math.round(previewFrame.width), 46)
    }

    Timer {
        id: sampleDebounce
        interval: 40
        onTriggered: panel.refreshSample()
    }

    Connections {
        target: EditorState.masking
        function onBrushSettingsChanged() { sampleDebounce.restart() }
    }

    Component.onCompleted: refreshSample()

    // ---- what the brush will lay down ----
    Rectangle {
        id: previewFrame
        visible: panel.showPreview
        width: parent.width
        height: 46
        radius: Theme.radiusSm
        color: Qt.rgba(0, 0, 0, 0.25)
        clip: true
        // The panel is often laid out after it is made (a folded section, a host still sizing), so
        // the sample is drawn again once the strip has its real width.
        onWidthChanged: sampleDebounce.restart()
        onVisibleChanged: if (visible) sampleDebounce.restart()

        Image {
            anchors.fill: parent
            source: panel.sampleUri
            fillMode: Image.Pad
            smooth: true
            cache: false
            // The sample is coverage, not colour — white is "the brush reaches here". While the
            // Eraser is in hand it is dimmed, because that coverage is what the stroke takes away.
            opacity: panel.erasing ? 0.6 : 1
        }

        Text {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.margins: Theme.spacingXs
            text: panel.erasing ? qsTr("Eraser") : panel.title
            color: Theme.c.transformInspector.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
    }

    // ---- the presets, as a brush list ----
    Flow {
        visible: panel.showPresets
        width: parent.width
        spacing: Theme.spacingXs

        Repeater {
            model: panel.masking.brushPresets()

            delegate: Rectangle {
                id: presetTile
                required property var modelData
                readonly property bool current: panel.masking.brushPreset === modelData.id
                width: Math.max(52, (panel.width - 3 * Theme.spacingXs) / 4)
                height: 44
                radius: 4
                color: current ? Qt.rgba(1, 1, 1, 0.14) : (tileArea.containsMouse ? Qt.rgba(1, 1, 1, 0.07)
                                                                                  : "transparent")
                border.width: current ? 1 : 0
                border.color: Theme.primary

                Image {
                    anchors.fill: parent
                    anchors.margins: 2
                    anchors.bottomMargin: 12
                    source: panel.masking.brushSample(Math.max(16, Math.round(presetTile.width) - 4), 26,
                                                      presetTile.modelData.id)
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                    cache: true
                }

                Text {
                    anchors.bottom: parent.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width - 4
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    text: presetTile.modelData.name
                    color: presetTile.current ? Theme.primary : Theme.c.transformInspector.foregroundMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                }

                MouseArea {
                    id: tileArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: panel.masking.applyBrushPreset(presetTile.modelData.id)
                }

                // Made on the first hover, as ThemedToggleButton does: the panel sits in three hosts.
                Loader {
                    id: tileTip
                    visible: false
                    readonly property bool want: tileArea.containsMouse
                    property bool made: false
                    onWantChanged: if (want) made = true
                    active: made || want
                    sourceComponent: Component {
                        ThemedToolTip {
                            parent: tileTip.parent
                            text: presetTile.modelData.name + " — " + presetTile.modelData.hint
                            Component.onCompleted: visible = Qt.binding(() => tileTip.want)
                        }
                    }
                }
            }
        }
    }

    // ---- the settings everyone reaches for ----
    BrushOptionRow {
        label: qsTr("Size")
        tooltip: qsTr("How wide the brush is, as a share of the clip's width. [ and ] change it while painting")
        from: 0.2
        to: 50
        decimals: 1
        suffix: " %"
        current: panel.masking.brushSize * 100
        onMoved: (v) => panel.masking.brushSize = v / 100
    }
    BrushOptionRow {
        label: qsTr("Hardness")
        tooltip: qsTr("How much of the dab is solid before it starts to fade out at the rim")
        current: panel.masking.brushHardness * 100
        onMoved: (v) => panel.masking.brushHardness = v / 100
    }
    BrushOptionRow {
        label: qsTr("Opacity")
        tooltip: qsTr("The most one stroke can lay down, however many times it crosses itself")
        from: 5
        current: panel.masking.brushOpacity * 100
        onMoved: (v) => panel.masking.brushOpacity = v / 100
    }
    BrushOptionRow {
        label: qsTr("Flow")
        tooltip: qsTr("How much each dab lays down. Below 100 % the paint builds up as you go over it again, up to the opacity")
        from: 1
        current: panel.masking.brushFlow * 100
        onMoved: (v) => panel.masking.brushFlow = v / 100
    }

    // ---- the rest, folded away ----
    CollapsibleSection {
        width: parent.width
        title: qsTr("Brush options")
        tooltip: qsTr("The shape of the tip and how it is stamped along the stroke")
        expanded: panel.optionsExpanded
        showSeparator: false
        onExpandedChanged: panel.optionsExpanded = expanded

        Column {
            width: parent.width
            spacing: Theme.spacingSm

            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                visible: panel.erasing && panel.masking.brushEraserOwnSettings
                text: qsTr("These are the Eraser's own settings. The Brush keeps the ones it had.")
                color: Theme.c.transformInspector.foregroundMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
            }

            Text {
                width: parent.width
                text: qsTr("Tip")
                color: Theme.c.transformInspector.foregroundMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
            }

            Flow {
                width: parent.width
                spacing: Theme.spacingXs

                Repeater {
                    model: [
                        { id: "round", label: qsTr("Round"), hint: qsTr("The circle every other tip starts from") },
                        { id: "square", label: qsTr("Square"), hint: qsTr("A flat chisel, as a marker leaves") },
                        { id: "chalk", label: qsTr("Chalk"), hint: qsTr("Grainy, with an edge that crumbles") },
                        { id: "spray", label: qsTr("Spray"), hint: qsTr("Speckles that build up where you linger") },
                        { id: "bristle", label: qsTr("Bristle"), hint: qsTr("A flat brush's bristles: streaks along the stroke when the tip follows it") }
                    ]

                    delegate: ThemedToggleButton {
                        required property var modelData
                        text: modelData.label
                        tooltip: modelData.hint
                        checked: panel.masking.brushTip === modelData.id
                        onClicked: panel.masking.brushTip = modelData.id
                    }
                }
            }

            BrushOptionRow {
                label: qsTr("Roundness")
                tooltip: qsTr("Squash the tip: below 100 % it is a nib, wide one way and thin the other")
                from: 2
                current: panel.masking.brushRoundness * 100
                onMoved: (v) => panel.masking.brushRoundness = v / 100
            }
            BrushOptionRow {
                label: qsTr("Angle")
                tooltip: qsTr("Which way a squashed or square tip points; measured from the stroke's own direction when the tip turns with it")
                from: -180
                to: 180
                suffix: "°"
                current: panel.masking.brushAngle
                onMoved: (v) => panel.masking.brushAngle = v
            }
            BrushOptionRow {
                label: qsTr("Spacing")
                tooltip: qsTr("The gap between dabs, as a share of the tip's width. Past 100 % the stroke breaks into separate marks")
                from: 1
                to: 200
                current: panel.masking.brushSpacing * 100
                onMoved: (v) => panel.masking.brushSpacing = v / 100
            }
            BrushOptionRow {
                label: qsTr("Scatter")
                tooltip: qsTr("Throw the dabs off the line, by up to this much of the brush's width")
                from: 0
                to: 400
                current: panel.masking.brushScatter * 100
                onMoved: (v) => panel.masking.brushScatter = v / 100
            }
            BrushOptionRow {
                label: qsTr("Count")
                tooltip: qsTr("Dabs stamped at each step, so a scattered brush can fill an area")
                from: 1
                to: 8
                decimals: 0
                suffix: ""
                current: panel.masking.brushCount
                onMoved: (v) => panel.masking.brushCount = Math.round(v)
            }
            BrushOptionRow {
                label: qsTr("Size jitter")
                tooltip: qsTr("How much each dab's size wanders")
                from: 0
                current: panel.masking.brushSizeJitter * 100
                onMoved: (v) => panel.masking.brushSizeJitter = v / 100
            }
            BrushOptionRow {
                label: qsTr("Angle jitter")
                tooltip: qsTr("How much each dab's angle wanders")
                from: 0
                current: panel.masking.brushAngleJitter * 100
                onMoved: (v) => panel.masking.brushAngleJitter = v / 100
            }
            BrushOptionRow {
                label: qsTr("Smoothing")
                tooltip: qsTr("Pull the line along behind the pointer, so a shaky hand still draws a clean curve")
                from: 0
                current: panel.masking.brushSmoothing * 100
                onMoved: (v) => panel.masking.brushSmoothing = v / 100
            }

            ThemedCheckBox {
                text: qsTr("The tip turns with the stroke")
                checked: panel.masking.brushFollowDirection
                onToggled: panel.masking.brushFollowDirection = checked
            }
            ThemedCheckBox {
                text: qsTr("Pressure changes size")
                checked: panel.masking.brushPressureSize
                onToggled: panel.masking.brushPressureSize = checked
            }
            ThemedCheckBox {
                text: qsTr("Pressure changes how much it lays down")
                checked: panel.masking.brushPressureOpacity
                onToggled: panel.masking.brushPressureOpacity = checked
            }
            ThemedCheckBox {
                text: qsTr("The Eraser keeps its own settings")
                checked: panel.masking.brushEraserOwnSettings
                onToggled: panel.masking.brushEraserOwnSettings = checked
            }
        }
    }

    // A labelled slider with its value, laid out like the Masking panel's rows.
    component BrushOptionRow: Row {
        id: optionRow
        property string label: ""
        property string tooltip: ""
        property real from: 0
        property real to: 100
        property real current: 0
        property int decimals: 0
        property string suffix: " %"
        signal moved(real value)

        width: parent ? parent.width : 0
        spacing: Theme.spacingSm

        Text {
            id: optionLabel
            width: 76
            anchors.verticalCenter: parent.verticalCenter
            text: optionRow.label
            color: Theme.c.transformInspector.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            elide: Text.ElideRight

            MouseArea {
                id: labelHover
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.NoButton
            }

            Loader {
                id: rowTip
                visible: false
                readonly property bool want: labelHover.containsMouse && optionRow.tooltip !== ""
                property bool made: false
                onWantChanged: if (want) made = true
                active: made || want
                sourceComponent: Component {
                    ThemedToolTip {
                        parent: rowTip.parent
                        text: optionRow.tooltip
                        Component.onCompleted: visible = Qt.binding(() => rowTip.want)
                    }
                }
            }
        }

        ThemedSlider {
            id: optionSlider
            width: Math.max(1, optionRow.width - 76 - optionRow.spacing)
            anchors.verticalCenter: parent.verticalCenter
            label: optionRow.label
            from: optionRow.from
            to: optionRow.to
            valueFormatter: function (v) { return Number(v).toFixed(optionRow.decimals) + optionRow.suffix }
            Binding on value {
                when: !optionSlider.pressed
                value: optionRow.current
            }
            onMoved: optionRow.moved(value)
        }
    }
}
