import QtQuick
import Quickshell
import qs.Ui

BarWidget {
    id: root
    moduleName: "omaxcompose"
    implicitWidth: button.implicitWidth
    implicitHeight: button.implicitHeight

    BarIconButton {
        id: button
        anchors.fill: parent
        bar: root.bar
        text: "⌨"
        tooltipText: "OmaXCompose"
        onPressed: function(mouseButton) {
            if (mouseButton === Qt.LeftButton)
                Quickshell.execDetached([Quickshell.env("HOME") + "/.config/omarchy/plugins/omaxcompose/bin/plugin-open"])
        }
    }
}
