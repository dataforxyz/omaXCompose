import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
 id: win
 width: 900; height: 680; minimumWidth: 560; minimumHeight: 420
 visible: true; title: "OmaXCompose"; color: "#101416"
 Material.theme: Material.Dark; Material.accent: theme.accent; Material.roundedScale: theme.radius
 property bool helpVisible: false
 property string sourceFilter: "Personal"
 function prettyKeys(keys) { return String(keys).split(/\s+/).map(function(k) { return k === "Multi_key" ? "Caps" : k === "space" ? "Space" : k }).join(" → ") }
 property string filterText: search.text.toLowerCase().trim()
 property var filteredEntries: {
   let entries = backend.entries, found = []
   for (let i = 0; i < entries.length; i++) {
     const e = entries[i]
     if ((sourceFilter === "All" || e.source === sourceFilter) && (filterText === "" || (String(e.keys) + " " + String(e.value) + " " + String(e.source) + " " + String(e.category)).toLowerCase().includes(filterText))) found.push(e)
   }
   return found
 }
 Shortcut { sequence: "Ctrl+F"; context: Qt.ApplicationShortcut; onActivated: search.forceActiveFocus() }
 Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; onActivated: { if (win.helpVisible) win.helpVisible = false; else if (search.text !== "") search.clear(); else search.focus = false } }
 Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; enabled: !search.activeFocus; onActivated: win.helpVisible = !win.helpVisible }
 Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !search.activeFocus; onActivated: Qt.quit() }
 Item {
  anchors.fill: parent
  LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
  LayoutMirroring.childrenInherit: true
  ColumnLayout {
   anchors.fill: parent; anchors.margins: 28; spacing: 14
   RowLayout {
    Layout.fillWidth: true
    ColumnLayout {
     Layout.fillWidth: true; spacing: 3
     Label { text: "OmaXCompose"; font.pixelSize: 28; font.bold: true; color: "#edf6f5" }
     Label { text: qsTr("Your compose key shortcuts, in one place."); color: "#a5b7b5"; font.pixelSize: 13 }
    }
    ToolButton { text: "?"; Accessible.name: qsTr("Keyboard shortcuts"); onClicked: win.helpVisible = !win.helpVisible }
    Button { text: qsTr("Reload"); onClicked: backend.reload() }
   }
   RowLayout {
    spacing: 6
    Button { text: qsTr("Personal"); highlighted: win.sourceFilter === "Personal"; contentItem: Label { text: qsTr("Personal"); color: win.sourceFilter === "Personal" ? theme.accent : "#a5b7b5"; font.bold: win.sourceFilter === "Personal"; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter } onClicked: win.sourceFilter = "Personal" }
    Button { text: qsTr("Omarchy"); highlighted: win.sourceFilter === "Omarchy"; contentItem: Label { text: qsTr("Omarchy"); color: win.sourceFilter === "Omarchy" ? theme.accent : "#a5b7b5"; font.bold: win.sourceFilter === "Omarchy"; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter } onClicked: win.sourceFilter = "Omarchy" }
    Button { text: qsTr("All"); highlighted: win.sourceFilter === "All"; contentItem: Label { text: qsTr("All"); color: win.sourceFilter === "All" ? theme.accent : "#a5b7b5"; font.bold: win.sourceFilter === "All"; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter } onClicked: win.sourceFilter = "All" }
   }
   TextField { id: search; Layout.fillWidth: true; placeholderText: qsTr("Search keys, text, or category"); selectByMouse: true }
   Label { visible: backend.error !== ""; Layout.fillWidth: true; text: backend.error; color: "#ff9b91"; wrapMode: Text.Wrap }
   Label { text: qsTr("Press and release Caps Lock, then type the keys shown."); color: "#b3c4c2"; wrapMode: Text.Wrap; Layout.fillWidth: true }
   Rectangle {
    Layout.fillWidth: true; Layout.fillHeight: true; color: "#182123"; radius: theme.radius; clip: true
    ListView {
     id: list; anchors.fill: parent; model: win.filteredEntries; spacing: 0
     ScrollBar.vertical: ScrollBar { }
     delegate: ItemDelegate {
      id: row; required property var modelData
      width: list.width; height: Math.max(66, rowLayout.implicitHeight + 22)
      hoverEnabled: true
      background: Rectangle { color: row.hovered ? "#283739" : "transparent" }
      contentItem: RowLayout {
       id: rowLayout; spacing: 18
       ColumnLayout {
        Layout.preferredWidth: 190; Layout.minimumWidth: 100; spacing: 4
        Label { text: win.prettyKeys(row.modelData.keys); color: theme.accent; font.bold: true; font.pixelSize: 15; elide: Text.ElideRight; Layout.fillWidth: true }
        Label { text: String(row.modelData.category || row.modelData.source); color: "#8ea5a3"; font.pixelSize: 11; elide: Text.ElideRight; Layout.fillWidth: true }
       }
       Label { text: String(row.modelData.value); textFormat: Text.PlainText; wrapMode: Text.Wrap; maximumLineCount: 4; elide: Text.ElideRight; color: "#edf6f5"; Layout.fillWidth: true }
      }
      Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: "#273436" }
     }
    }
    Label { anchors.centerIn: parent; visible: list.count === 0; text: qsTr("No shortcuts found."); color: "#a5b7b5" }
   }
   Label { text: qsTr("%1 shortcuts").arg(win.filteredEntries.length); color: "#8ea5a3"; font.pixelSize: 12 }
  }
  Rectangle {
   anchors.fill: parent; visible: win.helpVisible; color: "#cc000000"
   MouseArea { anchors.fill: parent; onClicked: win.helpVisible = false }
   Rectangle {
    anchors.centerIn: parent; width: Math.min(parent.width - 60, 400); height: helpColumn.implicitHeight + 48; color: "#243033"; radius: theme.radius
    Column { id: helpColumn; anchors.centerIn: parent; spacing: 12
     Label { text: qsTr("Keyboard shortcuts"); font.pixelSize: 20; font.bold: true }
     Label { text: qsTr("Ctrl+F  Search") }
     Label { text: qsTr("Escape  Clear search or close help") }
     Label { text: qsTr("?  Show this help") }
     Label { text: qsTr("Q  Quit") }
    }
   }
  }
 }
}
