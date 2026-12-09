import QtQuick
Rectangle { property string hex: "#ffffff"; property string tooltip: ""; signal edited(var value); implicitWidth: 60; implicitHeight: 24; radius: 4; color: hex; border.color: Theme.panelBorder }
