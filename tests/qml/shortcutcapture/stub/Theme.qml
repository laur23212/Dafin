pragma Singleton
import QtQuick

// Minimal stand-in: only the members ShortcutCaptureField.qml actually touches.
QtObject {
    readonly property int durationFast: 1
    readonly property int easing: Easing.Linear
    readonly property string monoFontFamily: "monospace"
    readonly property int fontSizeXs: 10

    readonly property QtObject c: QtObject {
        readonly property QtObject shortcutCaptureField: QtObject {
            readonly property int radius: 4
            readonly property color background: "#222222"
            readonly property color backgroundHover: "#333333"
            readonly property color backgroundCapturing: "#3a3a00"
            readonly property int borderWidth: 1
            readonly property int borderWidthFocus: 2
            readonly property color border: "#555555"
            readonly property color borderFocus: "#2a82da"
            readonly property color borderCapturing: "#e0c000"
            readonly property color foreground: "#ffffff"
            readonly property color foregroundCapturing: "#ffffff"
        }
    }

    function shortcutDisplay(chord) { return chord }
}
