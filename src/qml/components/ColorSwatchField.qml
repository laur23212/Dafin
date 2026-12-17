import QtQuick
import Drift

// Colour swatch that opens a picker, paired with a hex field for exact values.
Row {
    id: root

    // #RRGGBB or #AARRGGBB.
    property string hex: "#ffffffff"
    property string tooltip: qsTr("Choose colour")
    // Emitted once the user commits, never on every keystroke.
    signal edited(string value)
    signal eyedropperStarted()
    signal eyedropperEnded()

    // Dafin: an eyedropper button beside the swatch that applies the colour the moment it is
    // clicked, for a colour whose result shows in the preview (chroma key). Going through the
    // colour window looked as if the pick did nothing: the old colour was back until OK.
    property bool pickDirect: false
    property string pickTooltip: qsTr("Pick a colour from the window")
    property string pickPrompt: ""
    // After `edited`, for a colour that came from an eyedropper.
    signal pickedFromWindow(string value)

    function startPick() {
        const eyedropper = eyedropperLoader.ensure()
        eyedropper.taken = ""
        root.eyedropperStarted()
        eyedropper.open()
    }
    function _applyPick(value) {
        root.edited(value)
        swatchFlash.restart()
        root.pickedFromWindow(value)
    }

    spacing: 6

    IconButton {
        visible: root.pickDirect
        anchors.verticalCenter: parent.verticalCenter
        glyph: Theme.icons.pipette
        variant: "secondary"
        buttonSize: Theme.spacing3xl
        tooltip: root.pickTooltip
        onClicked: root.startPick()
    }

    ColorSwatchButton {
        id: swatch
        hex: root.hex
        tip: root.tooltip
        onActivated: {
            Haptics.press()
            const dialog = colorDialogLoader.ensure()
            dialog.selectedColor = root.hex
            dialog.open()
        }

        // Lights up when a picked colour lands in it.
        Rectangle {
            anchors.centerIn: parent
            width: parent.width + 8
            height: parent.height + 8
            radius: swatch.radius + 4
            color: "transparent"
            border.width: 2
            border.color: Theme.accent
            opacity: 0
            SequentialAnimation on opacity {
                id: swatchFlash
                running: false
                NumberAnimation { to: 1; duration: 120 }
                PauseAnimation { duration: 500 }
                NumberAnimation { to: 0; duration: 500 }
            }
        }
    }

    ThemedTextField {
        id: hexField
        width: 92
        text: root.hex
        color: Theme.c.colorSwatchField.foreground
        font.family: Theme.monoFontFamily
        font.pixelSize: Theme.fontSizeSm
        // Rejects malformed input instead of silently applying a typo.
        readonly property bool validHex: /^#([0-9a-fA-F]{6}|[0-9a-fA-F]{8})$/.test(text)
        errorText: validHex || text.length === 0 ? "" : qsTr("Enter a color like #FF0000")
        onEditingFinished: if (validHex) root.edited(text)
    }

    // The field is only rebound when it is not being typed into, so a project signal cannot wipe
    // a half-entered value.
    Connections {
        target: root
        function onHexChanged() {
            if (!hexField.activeFocus)
                hexField.text = root.hex
        }
    }

    LazyLoader {
        id: colorDialogLoader
        sourceComponent: Component {
            ThemedColorDialog {
                title: qsTr("Select Color")
                acceptOnPick: root.pickDirect
                pickPrompt: root.pickPrompt
                onAccepted: {
                    if (root.pickDirect && _pickTaken)
                        root._applyPick(root._toHex(selectedColor))
                    else
                        root.edited(root._toHex(selectedColor))
                }
                onEyedropperStarted: root.eyedropperStarted()
                onEyedropperEnded: root.eyedropperEnded()
            }
        }
    }

    LazyLoader {
        id: eyedropperLoader
        sourceComponent: Component {
            ColorEyedropper {
                property string taken: ""
                prompt: root.pickPrompt
                onPicked: (value) => taken = root._toHex(value)
                // Applied once the preview is back from the pick, so it is not put back over it.
                onClosed: {
                    root.eyedropperEnded()
                    if (taken.length > 0)
                        root._applyPick(taken)
                }
            }
        }
    }

    function _toHex(c) {
        const pad = function (v) {
            const h = Math.round(v * 255).toString(16)
            return h.length === 1 ? "0" + h : h
        }
        return "#" + pad(c.a) + pad(c.r) + pad(c.g) + pad(c.b)
    }
}
