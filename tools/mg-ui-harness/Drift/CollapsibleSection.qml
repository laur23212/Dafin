import QtQuick
Column { property string title: ""; property bool expanded: true; default property alias content: inner.data
    Text { text: parent.title; color: Theme.foreground; font.pixelSize: 12; font.bold: true }
    Column { id: inner; width: parent.width; visible: parent.expanded } }
