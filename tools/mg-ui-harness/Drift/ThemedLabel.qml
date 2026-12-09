import QtQuick
Text {
    property string tone: "muted"
    property string size: "xs"
    color: tone === "default" ? Theme.foreground : Theme.mutedForeground
    font.family: Theme.fontFamily
    font.pixelSize: size === "base" ? 14 : size === "sm" ? 12 : 11
}
