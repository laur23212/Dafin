pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: the Color Warper with all of its controls, for the Color panel's Warper tab.
Item {
    id: root

    property alias text: canvas.text
    property alias shown: canvas.shown
    // The height there is without scrolling.
    property real room: 460
    readonly property bool sideBySide: width >= 520
    readonly property real plotSize: Math.floor(Math.max(200, Math.min(460, room - Theme.controlHeightSm * 3,
                                                                       sideBySide ? width - 270 : width)))
    readonly property var plot: canvas.plot
    readonly property var picked: plot.selection
    readonly property bool hasPicked: picked.count > 0

    signal began()
    signal changed(string text)
    signal ended()

    implicitHeight: sideBySide ? Math.max(left.height, controls.height) : left.height + Theme.spacingLg + controls.height

    readonly property var webColumns: [6, 8, 12, 16, 24]
    readonly property var toneColumns: [4, 6, 8, 12, 16]
    readonly property var rows: [2, 3, 4, 6, 8, 12, 16]

    function sign(v, digits) {
        return (v > 0 ? "+" : "") + v.toFixed(digits)
    }

    component Caption: Text {
        color: Theme.mutedForeground
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }
    component ChoiceBox: ThemedComboBox {
        width: widestContentWidth + leftPadding + rightPadding
        implicitHeight: Theme.controlHeightSm
    }
    // A list of numbers; the present value shows even when the list lacks it (from a file).
    component SizeBox: ChoiceBox {
        property int value: 0
        property var choices: []
        model: choices.indexOf(value) >= 0 ? choices : choices.concat([value]).sort((a, b) => a - b)
        // A new list forgets the choice, so it is set again after either changes.
        function sync() { currentIndex = model.indexOf(value) }
        onValueChanged: Qt.callLater(sync)
        onModelChanged: Qt.callLater(sync)
        Component.onCompleted: sync()
    }

    Column {
        id: left
        width: root.sideBySide ? root.plotSize : parent.width
        spacing: Theme.spacingMd

        Flow {
            width: parent.width
            spacing: Theme.spacingSm
            ThemedChip {
                text: qsTr("Hue and saturation")
                selected: !canvas.tone
                onClicked: canvas.tone = false
            }
            ThemedChip {
                text: qsTr("Color and brightness")
                selected: canvas.tone
                onClicked: canvas.tone = true
            }
        }

        Rectangle {
            id: frame
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(root.plotSize, parent.width)
            height: width
            radius: Theme.radiusMd
            color: Theme.c.scopes.background
            clip: true

            ColorWarpCanvas {
                id: canvas
                anchors.fill: parent
                anchors.margins: 1
                lock: autoLock.checked ? lockSteps.currentIndex + 1 : 0
                onBegan: root.began()
                onChanged: text => root.changed(text)
                onEnded: root.ended()
            }
        }

        Caption {
            width: parent.width
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            text: !root.hasPicked ? qsTr("Drag a point to move its colors. Right-click pins a point in place.")
                : root.picked.brightTo !== undefined
                  ? qsTr("Color %1 → %2 · Brightness %3 → %4")
                        .arg(root.sign(root.picked.satFrom, 2)).arg(root.sign(root.picked.satTo, 2))
                        .arg(root.picked.brightFrom.toFixed(2)).arg(root.picked.brightTo.toFixed(2))
                  : qsTr("Hue %1° → %2° · Saturation %3 → %4")
                        .arg(Math.round(root.picked.hueFrom)).arg(Math.round(root.picked.hueTo))
                        .arg(root.picked.satFrom.toFixed(2)).arg(root.picked.satTo.toFixed(2))
        }
    }

    Column {
        id: controls
        x: root.sideBySide ? left.width + Theme.spacingXl : 0
        y: root.sideBySide ? 0 : left.height + Theme.spacingLg
        width: root.sideBySide ? Math.min(parent.width - x, 360) : parent.width
        spacing: Theme.spacingLg

        ThemedButton {
            width: Math.min(parent.width, 280)
            text: qsTr("Drag colors in the picture")
            onClicked: pictureLoader.open()
        }

        Column {
            width: parent.width
            spacing: Theme.spacingSm
            Row {
                spacing: Theme.spacingMd
                ThemedSwitch {
                    id: autoLock
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Auto Lock")
                    tooltip: qsTr("Keep the colors around the dragged point still")
                }
                ChoiceBox {
                    id: lockSteps
                    anchors.verticalCenter: parent.verticalCenter
                    enabled: autoLock.checked
                    model: [qsTr("1 point"), qsTr("2 points"), qsTr("3 points"), qsTr("4 points")]
                    tooltip: qsTr("How many points move, counted from the dragged one")
                }
            }
            Caption {
                width: parent.width
                wrapMode: Text.WordWrap
                text: autoLock.checked ? qsTr("Only the points near the dragged one move.")
                                       : qsTr("The grid is one piece: nearby colors come along.")
            }
        }

        Column {
            width: parent.width
            spacing: Theme.spacingSm
            Caption { text: canvas.tone ? qsTr("Grid: colors × brightness") : qsTr("Grid: hues × saturations") }
            Row {
                spacing: Theme.spacingMd
                SizeBox {
                    value: root.plot.across
                    choices: canvas.tone ? root.toneColumns : root.webColumns
                    tooltip: canvas.tone ? qsTr("Points across") : qsTr("Hues around the web")
                    onActivated: root.plot.setGrid(model[currentIndex], root.plot.up)
                }
                Caption {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "×"
                }
                SizeBox {
                    value: root.plot.up
                    choices: root.rows
                    tooltip: canvas.tone ? qsTr("Steps of brightness") : qsTr("Steps of saturation")
                    onActivated: root.plot.setGrid(root.plot.across, model[currentIndex])
                }
            }
            Flow {
                width: parent.width
                spacing: Theme.spacingMd
                ChoiceBox {
                    visible: canvas.tone
                    readonly property var axes: [240, 210, 180, 300]
                    model: [qsTr("Yellow – blue"), qsTr("Orange – sky"), qsTr("Red – cyan"), qsTr("Green – magenta")]
                    currentIndex: axes.indexOf(Math.round(root.plot.axis))
                    tooltip: qsTr("The two colors the grid runs between")
                    onActivated: root.plot.setAxis(axes[currentIndex])
                }
                ChoiceBox {
                    readonly property var models: ["hsp", "hsy", "hsv"]
                    model: ["HSP", "HSY", "HSV"]
                    currentIndex: models.indexOf(root.plot.model)
                    tooltip: qsTr("What counts as brightness: as the eye sees it, video luma, or the brightest channel")
                    onActivated: root.plot.setModel(models[currentIndex])
                }
            }
        }

        Column {
            width: parent.width
            spacing: Theme.spacingSm
            enabled: root.hasPicked
            opacity: enabled ? 1 : 0.5
            Caption {
                text: root.picked.count > 1 ? qsTr("%1 points selected").arg(root.picked.count) : qsTr("Selected point")
            }
            Row {
                spacing: Theme.spacingSm
                IconButton {
                    glyph: root.picked.pinned ? Theme.icons.lock : Theme.icons.lockOpen
                    active: !!root.picked.pinned
                    tooltip: root.picked.pinned ? qsTr("Unpin") : qsTr("Pin: this color stays as it is")
                    buttonSize: Theme.controlHeightSm
                    onClicked: root.plot.togglePins()
                }
                IconButton {
                    glyph: Theme.icons.reset
                    tooltip: qsTr("Put the selected points back")
                    buttonSize: Theme.controlHeightSm
                    onClicked: root.plot.resetSelected()
                }
                ThemedChip {
                    text: canvas.tone ? qsTr("Row") : qsTr("Ring")
                    tooltip: canvas.tone ? qsTr("Select every color this bright") : qsTr("Select every hue this saturated")
                    onClicked: root.plot.selectMore("ring")
                }
                ThemedChip {
                    text: canvas.tone ? qsTr("Column") : qsTr("Spoke")
                    tooltip: canvas.tone ? qsTr("Select every brightness of this color")
                                         : qsTr("Select every saturation of this hue")
                    onClicked: root.plot.selectMore("spoke")
                }
            }
            GradeSlider {
                id: lum
                property bool sliding: false
                visible: !canvas.tone
                width: parent.width
                label: qsTr("Brightness")
                value: root.picked.lum ?? 0
                onBegan: {
                    sliding = true
                    root.plot.beginLum()
                }
                onMoved: v => root.plot.setLum(v)
                onEnded: {
                    if (sliding)
                        root.plot.endLum()
                    sliding = false
                }
            }
        }
    }

    Loader {
        id: pictureLoader
        active: false
        function open() {
            active = true
            item.open()
        }
        sourceComponent: ColorWarpPicture { plot: root.plot }
    }
}
