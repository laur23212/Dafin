pragma Singleton
import QtQuick
QtObject {
    readonly property string fontFamily: "DejaVu Sans"
    readonly property color appBackground: "#111418"
    readonly property color panelBackground: "#1a1e24"
    readonly property color raisedBackground: "#232830"
    readonly property color panelBorder: "#2e343d"
    readonly property color foreground: "#e8eaed"
    readonly property color panelForeground: "#e8eaed"
    readonly property color mutedForeground: "#9aa3ad"
    readonly property color accent: "#4f8cff"
    readonly property color accentForeground: "#ffffff"
    readonly property color accentOnPanel: "#6ea0ff"
    readonly property color primary: "#4f8cff"
    readonly property color primaryForeground: "#ffffff"
    readonly property color destructive: "#ef5350"
    readonly property color constructive: "#43a047"
    readonly property color warning: "#f5a623"
    readonly property color previewLetterbox: "#0b0d10"
    readonly property color panelMuted: "#262b33"
    readonly property color popoverHover: "#2b313a"
    readonly property color focusRing: "#4f8cff"
    readonly property color sliderTrack: "#3a414b"
    readonly property color border: "#2e343d"
    readonly property color guideStrong: "#ffffff"
    readonly property real spacingXs: 2
    readonly property real spacingSm: 6
    readonly property real spacingMd: 10
    readonly property real spacingLg: 16
    readonly property real spacingXl: 24
    readonly property real spacing2xl: 28
    readonly property real spacing: 8
    readonly property real radiusXs: 2
    readonly property real radiusSm: 4
    readonly property real radiusMd: 6
    readonly property real radiusLg: 10
    readonly property real radiusPill: 999
    readonly property real controlHeight: 30
    readonly property real controlHeightSm: 26
    readonly property real panelHeaderHeight: 34
    readonly property real assetCardWidth: 150
    readonly property real assetCardGap: 10
    readonly property real iconSizeSm: 12
    readonly property real iconSizeMd: 14
    readonly property real iconSizeBase: 16
    readonly property real fontSizeXs: 11
    readonly property real fontSizeSm: 12
    readonly property real fontSizeBase: 13
    readonly property real fontSizeTiny: 9
    readonly property real borderWidth: 1
    readonly property int durationFast: 100
    readonly property var c: ({ pdfInspector: { foregroundMuted: "#9aa3ad", foreground: "#e8eaed" } })
    readonly property var icons: ({
        plus: "+", undo: "↶", redo: "↷", save: "💾", mousePointer: "➚", crosshair: "⌖", video: "🎥", mask: "◐",
        pencil: "✎", type: "T", square: "□", image: "▣", layers: "❏", chevronDown: "▾", chevronRight: "▸",
        chevronUp: "▴", x: "×", reset: "⟲", spline: "∿", eye: "◉", eyeOff: "○", link: "⛓", unlink: "⛓",
        trash: "🗑", circle: "○", warning: "⚠", info: "ⓘ", check: "✓", ellipsis: "…", gripVertical: "⋮", chevronsRightLeft: "•", copy: "•", linkTwo: "•", repeat: "•", shuffle: "•"
    })
}
