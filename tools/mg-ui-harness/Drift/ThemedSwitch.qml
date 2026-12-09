import QtQuick
import QtQuick.Controls.Basic
Switch { property string tooltip: ""; font.pixelSize: 12
    contentItem: Text { leftPadding: 44; text: parent.text; color: Theme.foreground; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter } }
