import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win

    width: 1060
    height: 690
    minimumWidth: 780
    minimumHeight: 540
    visible: true
    title: "OmaXCompose"
    color: "#111618"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    readonly property color panelColor: "#182022"
    readonly property color borderColor: "#303d40"
    readonly property color mutedColor: "#aebebf"
    property string sourceFilter: "Personal"
    property string selectedKeys: ""
    property bool editing: false
    property string originalKeys: ""
    property string notice: ""
    property string formError: ""
    readonly property bool dialogOpen: discard.visible || confirmDelete.visible || help.visible
    readonly property bool dirty: editing
        && (sequence.text !== sequence.initialText || replacement.text !== replacement.initialText)
    readonly property var filteredEntries: {
        const query = search.text.trim().toLowerCase()
        return backend.entries.filter(entry => {
            if (sourceFilter !== "All" && entry.source !== sourceFilter)
                return false
            return !query || [entry.keys, prettyKeys(entry.keys), entry.value, entry.source,
                              entry.category].join(" ").toLowerCase().includes(query)
        })
    }
    readonly property var selected: filteredEntries.find(entry => entry.keys === selectedKeys) || null

    function prettyKeys(keys) {
        return String(keys).split(/\s+/).map(key => {
            if (key === "Multi_key")
                return qsTr("Compose")
            return key === "space" ? qsTr("Space") : key
        }).join("  →  ")
    }

    function sourceLabel(source) {
        switch (source) {
        case "Personal": return qsTr("Personal")
        case "Omarchy": return qsTr("Omarchy")
        case "System": return qsTr("System")
        default: return qsTr("All shortcuts")
        }
    }

    function chooseSource(source) {
        sourceFilter = source
        selectedKeys = ""
        notice = ""
    }

    function startEditing(entry) {
        originalKeys = entry ? entry.keys : ""
        sequence.initialText = entry ? entry.keys : "Multi_key "
        replacement.initialText = entry ? entry.value : ""
        sequence.text = sequence.initialText
        replacement.text = replacement.initialText
        formError = ""
        notice = ""
        editing = true
        Qt.callLater(() => {
            sequence.forceActiveFocus()
            sequence.cursorPosition = sequence.length
        })
    }

    function save() {
        const keys = sequence.text.trim().replace(/\s+/g, " ")
        if (!backend.saveEntry(originalKeys, keys, replacement.text)) {
            formError = backend.actionError
            return
        }
        editing = false
        search.clear()
        sourceFilter = "Personal"
        selectedKeys = keys
        notice = qsTr("Shortcut saved. On Omarchy, run omarchy restart xcompose to apply.")
        list.positionViewAtIndex(filteredEntries.findIndex(entry => entry.keys === keys), ListView.Contain)
    }

    function remove() {
        if (!backend.deleteEntry(selectedKeys)) {
            notice = backend.actionError
            return
        }
        selectedKeys = ""
        notice = qsTr("Shortcut deleted. On Omarchy, run omarchy restart xcompose to apply.")
    }

    onClosing: close => {
        if (dirty) {
            close.accepted = false
            discard.closeWindow = true
            discard.open()
        }
    }

    Shortcut { sequence: "Ctrl+F"; enabled: !win.editing && !win.dialogOpen; onActivated: search.forceActiveFocus() }
    Shortcut { sequence: "Ctrl+N"; enabled: !win.editing && !win.dialogOpen; onActivated: win.startEditing(null) }
    Shortcut { sequence: "Ctrl+S"; enabled: win.editing && !win.dialogOpen; onActivated: win.save() }
    Shortcut {
        sequence: "Escape"
        enabled: !win.dialogOpen
        onActivated: {
            if (win.dirty)
                discard.open()
            else if (win.editing)
                win.editing = false
            else
                search.clear()
        }
    }
    Shortcut { sequence: "?"; enabled: !win.editing && !search.activeFocus && !win.dialogOpen; onActivated: help.open() }
    Shortcut { sequence: "Q"; enabled: !win.editing && !search.activeFocus && !win.dialogOpen; onActivated: win.close() }

    component EditorDialog: Dialog {
        id: dialog
        anchors.centerIn: parent
        modal: true
        Overlay.modal: Rectangle { color: "#98000000" }
        closePolicy: Popup.CloseOnEscape
        Material.theme: Material.Dark
        Material.accent: theme.accent
        Material.roundedScale: theme.radius
        header: Label {
            text: dialog.title
            padding: 22
            bottomPadding: 10
            font.pixelSize: 20
            font.bold: true
        }
        background: Rectangle {
            color: win.panelColor
            border.color: win.borderColor
            radius: theme.radius
        }
    }

    component PrimaryButton: Button {
        id: primary
        font.bold: true

        contentItem: Label {
            text: primary.text
            font: primary.font
            color: primary.enabled ? theme.accentForeground : win.mutedColor
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            implicitHeight: 40
            implicitWidth: 90
            radius: theme.radius
            color: !primary.enabled ? win.panelColor : primary.down
                ? Qt.darker(theme.accent, 1.18) : theme.accent
            border.width: primary.activeFocus ? 2 : 0
            border.color: theme.accentForeground
        }
    }

    component Rule: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: win.borderColor
    }

    component Muted: Label {
        color: win.mutedColor
        textFormat: Text.PlainText
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 16
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                Label { text: "OmaXCompose"; font.pixelSize: 28; font.bold: true }
                Muted { text: qsTr("Manage your Compose key shortcuts"); font.pixelSize: 14 }
            }
            Item { Layout.fillWidth: true }
            ToolButton {
                text: "?"
                Accessible.name: qsTr("Keyboard shortcuts")
                onClicked: help.open()
            }
            Button {
                text: qsTr("Reload")
                enabled: !win.editing
                onClicked: {
                    win.notice = ""
                    backend.reload()
                }
            }
            PrimaryButton {
                text: qsTr("New shortcut")
                enabled: !win.editing
                onClicked: win.startEditing(null)
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Repeater {
                model: ["Personal", "Omarchy", "System", "All"]

                delegate: Button {
                    required property string modelData
                    text: win.sourceLabel(modelData)
                    checkable: true
                    autoExclusive: true
                    checked: win.sourceFilter === modelData
                    enabled: !win.editing
                    onClicked: win.chooseSource(modelData)
                }
            }
            TextField {
                id: search
                Layout.fillWidth: true
                placeholderText: qsTr("Search keys or output")
                selectByMouse: true
                enabled: !win.editing
            }
        }

        RowLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true
            spacing: 16

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: win.panelColor
                border.color: win.borderColor
                radius: theme.radius
                clip: true

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 1
                    spacing: 0

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.margins: 14
                        spacing: 12

                        Muted {
                            Layout.preferredWidth: list.width * 0.48
                            text: qsTr("Key sequence")
                            font.bold: true
                        }
                        Muted { Layout.fillWidth: true; text: qsTr("Output"); font.bold: true }
                    }
                    Rule {}
                    ListView {
                        id: list
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: win.filteredEntries
                        ScrollBar.vertical: ScrollBar {}
                        currentIndex: win.filteredEntries.findIndex(entry => entry.keys === win.selectedKeys)
                        keyNavigationEnabled: false

                        function selectOffset(offset) {
                            if (!count)
                                return
                            const index = Math.max(0, Math.min(count - 1, currentIndex + offset))
                            win.selectedKeys = win.filteredEntries[index].keys
                            positionViewAtIndex(index, ListView.Contain)
                        }

                        Keys.onDownPressed: selectOffset(1)
                        Keys.onUpPressed: selectOffset(-1)
                        Keys.onReturnPressed: {
                            if (win.selected && win.selected.editable)
                                win.startEditing(win.selected)
                        }

                        delegate: ItemDelegate {
                            id: row
                            required property var modelData
                            width: ListView.view.width
                            height: 58
                            enabled: !win.editing
                            highlighted: win.selectedKeys === modelData.keys
                            onClicked: {
                                win.selectedKeys = modelData.keys
                                list.forceActiveFocus()
                                win.notice = ""
                            }
                            onDoubleClicked: {
                                if (modelData.editable)
                                    win.startEditing(modelData)
                            }

                            background: Rectangle {
                                color: row.highlighted ? "#344044" : row.hovered ? "#243034" : win.panelColor
                                Rectangle {
                                    width: 3
                                    height: parent.height
                                    visible: row.highlighted
                                    color: theme.accent
                                }
                                Rectangle {
                                    anchors.bottom: parent.bottom
                                    width: parent.width
                                    height: 1
                                    color: win.borderColor
                                }
                            }
                            contentItem: RowLayout {
                                spacing: 12

                                Label {
                                    Layout.preferredWidth: list.width * 0.48
                                    Layout.maximumWidth: Layout.preferredWidth
                                    text: win.prettyKeys(row.modelData.keys)
                                    color: row.highlighted ? theme.accent : palette.windowText
                                    font.family: "monospace"
                                    font.pixelSize: 14
                                    elide: Text.ElideRight
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: row.modelData.value
                                    textFormat: Text.PlainText
                                    font.pixelSize: 15
                                    elide: Text.ElideRight
                                }
                            }
                        }

                        Muted {
                            anchors.centerIn: parent
                            visible: list.count === 0
                            text: search.text ? qsTr("No matching shortcuts") : qsTr("No shortcuts in this view")
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillHeight: true
                Layout.preferredWidth: Math.min(335, win.width * 0.37)
                color: win.panelColor
                border.color: win.borderColor
                radius: theme.radius

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 12
                    visible: !win.editing

                    Label {
                        Layout.fillWidth: true
                        text: win.selected ? qsTr("Shortcut details") : qsTr("Select a shortcut")
                        font.bold: true
                        font.pixelSize: 20
                    }
                    Muted {
                        Layout.fillWidth: true
                        text: win.selected ? win.sourceLabel(win.selected.source)
                            : qsTr("Choose a shortcut to see its keys and output, or create a personal shortcut.")
                        wrapMode: Text.WordWrap
                    }
                    Rule { visible: !!win.selected }
                    Label {
                        Layout.fillWidth: true
                        visible: !!win.selected
                        text: win.selected ? win.prettyKeys(win.selected.keys) : ""
                        color: theme.accent
                        font.family: "monospace"
                        font.pixelSize: 15
                        wrapMode: Text.Wrap
                    }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: !!win.selected
                        clip: true

                        TextArea {
                            text: win.selected ? win.selected.value : ""
                            textFormat: TextEdit.PlainText
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextEdit.Wrap
                            font.pixelSize: 17
                            Accessible.name: qsTr("Shortcut output")
                        }
                    }
                    Item { Layout.fillHeight: true; visible: !win.selected }
                    Muted {
                        Layout.fillWidth: true
                        visible: !!win.selected && !win.selected.editable
                        text: qsTr("This shortcut comes from an included file.")
                        wrapMode: Text.WordWrap
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: !!win.selected && win.selected.editable

                        PrimaryButton { text: qsTr("Edit"); onClicked: win.startEditing(win.selected) }
                        Item { Layout.fillWidth: true }
                        Button { text: qsTr("Delete"); onClicked: confirmDelete.open() }
                    }
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 8
                    visible: win.editing

                    Label {
                        Layout.fillWidth: true
                        text: win.originalKeys ? qsTr("Edit shortcut") : qsTr("New shortcut")
                        font.bold: true
                        font.pixelSize: 20
                    }
                    Label { text: qsTr("Key sequence") }
                    TextField {
                        id: sequence
                        property string initialText: ""
                        Layout.fillWidth: true
                        font.family: "monospace"
                        selectByMouse: true
                        Accessible.name: qsTr("Key sequence")
                    }
                    Muted {
                        Layout.fillWidth: true
                        text: qsTr("Use XCompose key names separated by spaces, for example Multi_key space m.")
                        wrapMode: Text.WordWrap
                    }
                    Label { text: qsTr("Output text") }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true

                        TextArea {
                            id: replacement
                            property string initialText: ""
                            placeholderText: qsTr("Text to insert")
                            textFormat: TextEdit.PlainText
                            wrapMode: TextEdit.Wrap
                            selectByMouse: true
                            Accessible.name: qsTr("Output text")
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: win.formError !== ""
                        text: win.formError
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                        color: "#ffa99c"
                    }
                    RowLayout {
                        Layout.fillWidth: true

                        Button {
                            text: qsTr("Cancel")
                            onClicked: win.dirty ? discard.open() : win.editing = false
                        }
                        Item { Layout.fillWidth: true }
                        PrimaryButton { text: qsTr("Save shortcut"); onClicked: win.save() }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 16

            Muted { text: list.count === 1 ? qsTr("1 shortcut") : qsTr("%n shortcuts", "", list.count) }
            Label {
                Layout.fillWidth: true
                text: win.notice || backend.error
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: backend.error && !win.notice ? "#ffa99c" : win.mutedColor
                ToolTip.visible: statusHover.hovered && text !== ""
                ToolTip.text: text
                HoverHandler { id: statusHover }
            }
        }
    }

    EditorDialog {
        id: confirmDelete
        width: 380
        title: qsTr("Delete shortcut?")
        footer: RowLayout {
            Item { Layout.fillWidth: true }
            Button { text: qsTr("Cancel"); onClicked: confirmDelete.reject() }
            Button {
                text: qsTr("Delete shortcut")
                Layout.rightMargin: 16
                Material.foreground: "#ffd9d3"
                background: Rectangle {
                    radius: theme.radius
                    color: parent.down ? "#a2443b" : "#823730"
                }
                onClicked: confirmDelete.accept()
            }
        }
        onAccepted: win.remove()

        contentItem: Label {
            text: win.selected ? qsTr("Remove %1 from your personal Compose file.")
                .arg(win.prettyKeys(win.selected.keys)) : ""
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
    }

    EditorDialog {
        id: discard
        property bool closeWindow: false
        width: 360
        title: qsTr("Discard unsaved changes?")
        footer: RowLayout {
            Item { Layout.fillWidth: true }
            Button { text: qsTr("Keep editing"); onClicked: discard.reject() }
            Button { text: qsTr("Discard"); Layout.rightMargin: 16; onClicked: discard.accept() }
        }
        onAccepted: {
            win.editing = false
            if (closeWindow)
                win.close()
        }
        onClosed: closeWindow = false
    }

    EditorDialog {
        id: help
        width: 360
        title: qsTr("Keyboard shortcuts")
        standardButtons: Dialog.Close

        ColumnLayout {
            Label { text: qsTr("Ctrl+F   Search shortcuts") }
            Label { text: qsTr("Ctrl+N   New shortcut") }
            Label { text: qsTr("Ctrl+S   Save shortcut") }
            Label { text: qsTr("Esc       Clear search or cancel editing") }
            Label { text: qsTr("Q           Quit") }
        }
    }
}
