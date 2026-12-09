import QtQuick
import QtQuick.Controls.Basic
CheckBox { property string tooltip: ""; font.pixelSize: 12
    contentItem: Text { leftPadding: 22; text: parent.text; color: Theme.foreground; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter } }
