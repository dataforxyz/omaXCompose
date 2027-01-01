import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtCore

ApplicationWindow {
    id: win

    width: 1060
    height: 690
    minimumWidth: 420
    minimumHeight: 460
    visible: true
    title: "OmaXCompose"
    color: "#111618"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    readonly property color panelColor: "#182022"
    readonly property color borderColor: "#303d40"
    readonly property int toolbarHeight: 32
    readonly property int dialogButtonHeight: 40
    readonly property color mutedColor: "#aebebf"
    readonly property color foregroundColor: "#eef4f5"
    property string sourceFilter: "Personal"
    property string searchMode: "All"
    property string selectedKeys: ""
    property var selection: []
    property string selectionAnchor: ""
    property bool editing: false
    property bool creating: false
    property bool showShortcutPane: false
    readonly property bool narrowLayout: width < 740
    readonly property bool compactInspector: narrowLayout && (editing || (showShortcutPane && !!singleSelected))
    property bool loadingDraft: false
    property bool applyOfferShown: false
    property bool diskReviewPending: false
    readonly property bool browsingEnabled: !editing && !keyCapture.active
    property string beforeRecording: ""
    property bool confirmRepeatedCompose: false
    property bool wasEditingBeforeRecording: false
    property string originalKeys: ""
    property string sequenceText: ""
    property int selectedKey: -1
    property bool showKeyNames: false
    readonly property var sequenceKeys: sequenceText.trim() ? sequenceText.trim().split(/\s+/) : []
    readonly property var sequenceConflict: {
        if (!editing || !sequenceKeys.length || sequenceKeys.join(" ") === originalKeys
            || (sequenceKeys.length === 1 && sequenceKeys[0] === "Multi_key"))
            return {}
        // Refresh the conflict when the backend reloads its definitions.
        backend.entries
        return backend.sequenceConflict(originalKeys, sequenceKeys.join(" "))
    }
    readonly property bool likelySaveConflict: sequenceConflict.kind === "duplicate" || sequenceConflict.kind === "overlap"
    readonly property string conflictText: {
        const keys = prettyKeys(sequenceConflict.keys || "")
        switch (sequenceConflict.kind) {
        case "duplicate": return qsTr("A personal shortcut already uses %1.").arg(keys)
        case "overlap": return qsTr("This sequence overlaps with %1.").arg(keys)
        case "override": return qsTr("Saving will override the included shortcut %1.").arg(keys)
        default: return ""
        }
    }
    readonly property var keyChoices: [
        "Multi_key", "space", "Return", "Tab", "BackSpace", "Delete", "Escape",
        "Left", "Right", "Up", "Down", "Home", "End", "Page_Up", "Page_Down",
        "apostrophe", "quotedbl", "comma", "period", "slash", "backslash",
        "minus", "underscore", "equal", "plus", "semicolon", "colon", "question",
        "exclam", "at", "numbersign", "asciitilde", "grave", "dead_acute",
        "dead_grave", "dead_diaeresis", "dead_circumflex"
    ].concat("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789".split(""))
    property string notice: ""
    property string formError: ""
    property int composeRevision: 0
    property int appliedRevision: 0
    property int applyingRevision: 0
    readonly property bool canDeleteSelection: selectedEntries.length > 0
        && selectedEntries.every(entry => entry.editable)
    readonly property bool canDeleteFromKeyboard: canDeleteSelection
        && !editing && !dialogOpen && list.activeFocus
    readonly property bool dialogOpen: discard.visible || confirmDelete.visible || diskReview.visible || help.visible || preferences.visible
    readonly property bool dirty: editing
        && (sequenceKeys.join(" ") !== (originalKeys || "Multi_key") || replacement.text !== replacement.initialText)
    readonly property int outputBytes: backend.byteCount(replacement.text)
    readonly property int outputCharacters: backend.characterCount(replacement.text)
    readonly property bool outputOverLimit: outputBytes > backend.maxOutputBytes
    readonly property string outputLimitText: outputOverLimit
        ? qsTr("Output is %1 bytes. XCompose skips shortcuts over %2 bytes.")
            .arg(outputBytes).arg(backend.maxOutputBytes)
        : ""
    readonly property bool autoSaveReady: settings.autoSave && dirty && !loadingDraft
        && !keyCapture.active && !dialogOpen && !diskReviewPending && !formError
        && !keyActions.visible && !keyPicker.popup.visible && !conflictText && !outputOverLimit
        && sequenceKeys.length > 0 && (sequenceKeys.join(" ") !== "Multi_key" || originalKeys === "Multi_key")
        && replacement.text.length > 0

    Settings {
        id: settings
        property bool autoSave: false
        property bool autoApply: false
    }

    Timer {
        id: saveDelay
        interval: 1500
        onTriggered: {
            if (win.autoSaveReady)
                win.save(true)
        }
    }
    onAutoSaveReadyChanged: {
        if (autoSaveReady)
            saveDelay.restart()
        else
            saveDelay.stop()
    }

    Timer {
        id: applyDelay
        interval: 500
        onTriggered: {
            if (settings.autoApply && backend.canApply && !backend.applying
                && win.composeRevision !== win.appliedRevision)
                win.applySavedChanges()
        }
    }
    readonly property var filteredEntries: {
        const input = search.text.toLowerCase()
        const query = input.trim() || input
        const spaceKeyQuery = query === "space" || /^ +$/.test(query)
        return backend.entries.filter(entry => {
            if (sourceFilter !== "All" && entry.source !== sourceFilter)
                return false
            if (!query)
                return true
            if (searchMode !== "Keys" && entry.value.toLowerCase().includes(query))
                return true
            if (searchMode === "Output")
                return false
            const keys = entry.keys.split(/\s+/)
            if (spaceKeyQuery)
                return keys.includes("space")
            const labels = keys.map(keyLabel)
            return entry.keys.toLowerCase().includes(query)
                || labels.join(" ").toLowerCase().includes(query)
                || labels.join("  →  ").toLowerCase().includes(query)
        })
    }
    readonly property var selectedEntries: {
        const keys = new Set(selection)
        return filteredEntries.filter(entry => keys.has(entry.keys))
    }
    readonly property int oversizedCount: filteredEntries.filter(entry => entry.tooLong).length
    readonly property string oversizedSummary: oversizedCount === 0 ? ""
        : oversizedCount === 1
            ? qsTr("1 shortcut exceeds XCompose's %1-byte limit").arg(backend.maxOutputBytes)
            : qsTr("%1 shortcuts exceed XCompose's %2-byte limit")
                .arg(oversizedCount).arg(backend.maxOutputBytes)
    readonly property var singleSelected: selectedEntries.length === 1 ? selectedEntries[0] : null

    function clearSelection() {
        showShortcutPane = false
        selection = []
        selectedKeys = ""
        selectionAnchor = ""
    }

    function selectRow(keys, modifiers = Qt.NoModifier) {
        const extend = modifiers & Qt.ShiftModifier
        const toggle = modifiers & Qt.ControlModifier
        const index = filteredEntries.findIndex(entry => entry.keys === keys)
        const anchor = filteredEntries.findIndex(entry => entry.keys === selectionAnchor)
        if (extend && anchor >= 0) {
            const range = filteredEntries.slice(Math.min(anchor, index), Math.max(anchor, index) + 1)
                .map(entry => entry.keys)
            selection = toggle ? Array.from(new Set(selection.concat(range))) : range
        } else {
            selectionAnchor = keys
            if (toggle)
                selection = selection.includes(keys) ? selection.filter(key => key !== keys) : selection.concat(keys)
            else
                selection = [keys]
        }
        selectedKeys = selection.includes(keys) ? keys : selection[selection.length - 1] || ""
        notice = ""
    }

    function keyLabel(key) {
        switch (key) {
        case "Multi_key": return qsTr("Compose")
        case "space": return qsTr("Space")
        case "Return": return qsTr("Enter")
        case "BackSpace": return qsTr("Backspace")
        case "Page_Up": return qsTr("Page Up")
        case "Page_Down": return qsTr("Page Down")
        case "apostrophe": return "'"
        case "quotedbl": return '"'
        case "comma": return ","
        case "period": return "."
        case "slash": return "/"
        case "backslash": return "\\"
        case "minus": return "-"
        case "underscore": return "_"
        case "equal": return "="
        case "plus": return "+"
        case "semicolon": return ";"
        case "colon": return ":"
        case "question": return "?"
        case "exclam": return "!"
        case "at": return "@"
        case "numbersign": return "#"
        case "grave": return "`"
        case "asciitilde": return "~"
        default: return key
        }
    }

    function prettyKeys(keys) {
        return String(keys).split(/\s+/).map(keyLabel).join("  →  ")
    }

    function putKey(key) {
        editing = true
        const keys = sequenceKeys.slice()
        if (selectedKey >= 0) {
            keys[selectedKey] = key
            selectedKey = -1
        } else {
            keys.push(key)
            Qt.callLater(() => {
                keyStrip.contentX = Math.max(0, keyStrip.contentWidth - keyStrip.width)
            })
        }
        sequenceText = keys.join(" ")
        formError = ""
    }

    function removeKey() {
        editing = true
        const keys = sequenceKeys.slice()
        keys.splice(selectedKey >= 0 ? selectedKey : keys.length - 1, 1)
        sequenceText = keys.join(" ")
        selectedKey = -1
        formError = ""
    }

    Connections {
        target: keyCapture
        function onChanged() {
            if (!keyCapture.active)
                win.confirmRepeatedCompose = false
        }
        function onKeyCaptured(keysym) {
            if (win.selectedKey >= 0) {
                keyCapture.active = false
            } else {
                if (keysym === "Multi_key" && win.sequenceText === "Multi_key" && !win.confirmRepeatedCompose) {
                    win.confirmRepeatedCompose = true
                    return
                }
                win.confirmRepeatedCompose = false
                if (keysym === "BackSpace") {
                    if (win.sequenceKeys.length > 1)
                        win.removeKey()
                    return
                }
            }
            win.putKey(keysym)
        }
        function onCancelRequested() { win.finishRecording() }
    }

    Connections {
        target: backend
        function onApplyFinished(success) {
            if (success) {
                win.appliedRevision = win.applyingRevision
                if (win.appliedRevision === win.composeRevision) {
                    win.notice = qsTr("XCompose restarted")
                    applyPrompt.close()
                }
            } else {
                win.notice = qsTr("XCompose restart failed")
                applyPrompt.open()
            }
            if (success && settings.autoApply && win.appliedRevision !== win.composeRevision)
                applyDelay.restart()
        }
    }

    function finishRecording() {
        keyCapture.active = false
        if (selectedKey < 0 && sequenceKeys.length === 1 && beforeRecording) {
            sequenceText = beforeRecording
            editing = wasEditingBeforeRecording
        }
        selectedKey = -1
        beforeRecording = ""
    }

    function composeChanged(message) {
        composeRevision++
        notice = backend.canApply ? message : qsTr("%1. Restart your input method to apply.").arg(message)
        if (backend.canApply && settings.autoApply) {
            if (!backend.applying)
                applyDelay.restart()
            return
        }
        if (backend.canApply && !applyOfferShown) {
            applyOfferShown = true
            applyPrompt.open()
        }
    }

    function applySavedChanges() {
        notice = qsTr("Restarting XCompose…")
        applyingRevision = composeRevision
        backend.applyChanges()
    }

    onEditingChanged: {
        if (!editing)
            keyCapture.active = false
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
        keyCapture.active = false
        sourceFilter = source
        clearSelection()
        notice = ""
    }

    function loadDraft(entry) {
        keyCapture.active = false
        loadingDraft = true
        originalKeys = entry ? entry.keys : ""
        sequenceText = entry ? entry.keys : "Multi_key"
        selectedKey = -1
        showKeyNames = false
        keyStrip.contentX = 0
        replacement.initialText = entry ? entry.value : ""
        replacement.text = replacement.initialText
        formError = ""
        diskReviewPending = false
        loadingDraft = false
    }

    onSingleSelectedChanged: {
        if (editing)
            return
        if (!singleSelected || !singleSelected.editable) {
            originalKeys = ""
        } else if (originalKeys !== singleSelected.keys || replacement.initialText !== singleSelected.value) {
            loadDraft(singleSelected)
        }
    }
    onActiveChanged: {
        if (!active && keyCapture.active)
            finishRecording()
    }

    function startEditing(entry) {
        showShortcutPane = true
        if (entry) {
            if (entry.editable)
                replacement.forceActiveFocus()
            return
        }
        creating = true
        editing = true
        clearSelection()
        showShortcutPane = true
        loadDraft(null)
        Qt.callLater(() => recordButton.forceActiveFocus())
    }

    function backToList() {
        if (keyCapture.active)
            finishRecording()
        if (dirty) {
            discard.open()
            return
        }
        endEditing()
    }

    function endEditing() {
        if (narrowLayout)
            showShortcutPane = false
        keyCapture.active = false
        editing = false
        creating = false
        if (singleSelected && singleSelected.editable)
            loadDraft(singleSelected)
        list.forceActiveFocus()
    }

    function save(automatic = false) {
        if (diskReviewPending) {
            reviewDiskVersion()
            if (diskReviewPending)
                return
        }
        keyCapture.active = false
        const keys = sequenceKeys.join(" ")
        if (!keys || (keys === "Multi_key" && keys !== originalKeys)) {
            formError = qsTr("Add a key to complete the sequence.")
            return
        }
        if (!backend.saveEntry(originalKeys, keys, replacement.text)) {
            formError = backend.actionError
            if (backend.editConflict) {
                reviewDiskVersion()
                if (!diskReviewPending && !formError)
                    formError = qsTr("The file was refreshed. Save again to retry.")
            }
            return
        }
        if (creating) {
            search.clear()
            sourceFilter = "Personal"
        }
        const index = filteredEntries.findIndex(entry => entry.keys === keys)
        if (index >= 0) {
            selectRow(keys)
            list.positionViewAtIndex(index, ListView.Contain)
        } else {
            clearSelection()
        }
        if (automatic && index >= 0) {
            showShortcutPane = true
            originalKeys = keys
            replacement.initialText = replacement.text
            creating = false
            editing = false
        } else {
            endEditing()
        }
        composeChanged(index < 0 ? qsTr("Shortcut saved outside the current filter")
            : automatic ? qsTr("Shortcut autosaved") : qsTr("Shortcut saved"))
    }

    function reviewDiskVersion() {
        backend.reload()
        if (!backend.personalFileReadable) {
            formError = backend.error
            return
        }
        const entry = backend.entries.find(row => row.editable && row.keys === originalKeys)
        if (entry && entry.value === replacement.initialText) {
            diskReviewPending = false
            diskReview.diskEntry = null
            formError = ""
            return
        }
        diskReview.diskEntry = entry || null
        diskReviewPending = true
        diskReview.open()
    }

    onSequenceTextChanged: {
        if (!loadingDraft && !diskReviewPending)
            formError = ""
        if (autoSaveReady)
            saveDelay.restart()
    }

    function askDelete() {
        if (!canDeleteSelection)
            return
        confirmDelete.entries = selectedEntries.slice()
        confirmDelete.open()
    }

    function remove(entries = selectedEntries) {
        const keys = entries.map(entry => entry.keys)
        const index = list.currentIndex
        if (!keys.length || !backend.deleteEntries(keys)) {
            notice = backend.actionError
            return
        }
        clearSelection()
        if (index >= 0 && filteredEntries.length)
            selectRow(filteredEntries[Math.min(index, filteredEntries.length - 1)].keys)
        list.forceActiveFocus()
        composeChanged(keys.length === 1
            ? qsTr("Shortcut deleted")
            : qsTr("%n shortcuts deleted", "", keys.length))
    }

    onClosing: close => {
        if (keyCapture.active)
            finishRecording()
        if (backend.applying) {
            close.accepted = false
            applyPrompt.open()
            return
        }
        if (dirty) {
            close.accepted = false
            discard.closeWindow = true
            discard.open()
        }
    }

    Shortcut {
        sequence: "Ctrl+F"
        enabled: win.browsingEnabled && !win.dialogOpen
        onActivated: {
            win.showShortcutPane = false
            search.forceActiveFocus()
        }
    }
    Shortcut { sequence: "Ctrl+N"; enabled: win.browsingEnabled && !win.dialogOpen; onActivated: win.startEditing(null) }
    Shortcut {
        sequence: "Ctrl+S"
        enabled: win.dirty && !win.dialogOpen && !keyCapture.active && (!win.outputOverLimit || win.diskReviewPending)
        onActivated: win.save()
    }
    Shortcut {
        sequence: "Delete"
        enabled: win.canDeleteFromKeyboard
        autoRepeat: false
        onActivated: win.askDelete()
    }
    Shortcut {
        sequence: "Shift+Delete"
        enabled: win.canDeleteFromKeyboard
        autoRepeat: false
        onActivated: win.remove()
    }
    Shortcut {
        sequence: "Escape"
        enabled: !win.dialogOpen && !keyCapture.active && !keyPicker.popup.visible && !keyActions.visible
        autoRepeat: false
        onActivated: {
            if (win.selectedKey >= 0)
                win.selectedKey = -1
            else if (win.dirty)
                discard.open()
            else if (win.editing)
                win.endEditing()
            else if (win.compactInspector)
                win.backToList()
            else if (search.text)
                search.clear()
            else if (search.activeFocus)
                list.forceActiveFocus()
            else
                win.clearSelection()
        }
    }
    Shortcut { sequence: "?"; enabled: !win.editing && !search.activeFocus && !output.activeFocus && !replacement.activeFocus && !rawKeys.activeFocus && !win.dialogOpen; onActivated: help.open() }
    Shortcut { sequence: "Q"; enabled: !win.editing && !search.activeFocus && !output.activeFocus && !replacement.activeFocus && !rawKeys.activeFocus && !win.dialogOpen; onActivated: win.close() }

    component DeleteButton: SecondaryButton {
        text: qsTr("Delete")
        enabled: !keyCapture.active
        onClicked: win.askDelete()
        ToolTip.visible: hovered || shiftClick.containsMouse
        ToolTip.delay: 600
        ToolTip.text: qsTr("Shift-click to delete without confirmation")

        MouseArea {
            id: shiftClick
            anchors.fill: parent
            hoverEnabled: true
            onPressed: mouse => { mouse.accepted = !!(mouse.modifiers & Qt.ShiftModifier) }
            onClicked: win.remove()
        }
    }

    component SecondaryButton: Button {
        id: secondary
        horizontalPadding: 12
        verticalPadding: 7
        topInset: 0
        bottomInset: 0
        background: Rectangle {
            implicitHeight: 38
            color: secondary.checked || (secondary.enabled && (secondary.hovered || secondary.down))
                ? "#283438" : win.panelColor
            border.color: secondary.activeFocus ? theme.accent : win.borderColor
            radius: theme.radius
        }
        opacity: enabled ? 1 : 0.55
    }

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
        opacity: enabled ? 1 : 0.55
        topInset: 0
        bottomInset: 0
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
        anchors.margins: 14
        spacing: 8
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                visible: !win.compactInspector
                Layout.fillWidth: true
                text: "OmaXCompose"
                font.pixelSize: win.narrowLayout ? 17 : 20
                font.bold: true
            }
            SecondaryButton {
                visible: win.compactInspector
                Layout.preferredHeight: win.toolbarHeight
                text: qsTr("Back to list")
                onClicked: win.backToList()
            }
            Item { visible: win.compactInspector; Layout.fillWidth: true }
            ToolButton {
                Layout.preferredHeight: win.toolbarHeight
                Layout.preferredWidth: win.toolbarHeight
                padding: 0
                text: "?"
                Accessible.name: qsTr("Keyboard shortcuts")
                enabled: !keyCapture.active
                onClicked: help.open()
            }
            SecondaryButton {
                Layout.preferredHeight: win.toolbarHeight
                text: qsTr("Settings")
                enabled: !keyCapture.active
                onClicked: preferences.open()
            }
            SecondaryButton {
                Layout.preferredHeight: win.toolbarHeight
                text: qsTr("Reload")
                visible: !win.narrowLayout
                enabled: win.browsingEnabled
                onClicked: {
                    win.notice = ""
                    backend.reload()
                }
            }
            PrimaryButton {
                Layout.preferredHeight: win.toolbarHeight
                text: qsTr("New shortcut")
                leftPadding: 10
                rightPadding: 10
                visible: !win.compactInspector
                enabled: win.browsingEnabled
                onClicked: win.startEditing(null)
            }
        }

        GridLayout {
            Layout.fillWidth: true
            visible: !win.compactInspector
            columns: win.narrowLayout ? 2 : 3
            columnSpacing: 6
            rowSpacing: 6

            RowLayout {
                Layout.columnSpan: win.narrowLayout ? 2 : 1
                spacing: 6
                Repeater {
                    model: ["Personal", "Omarchy", "System", "All"]

                    delegate: SecondaryButton {
                        required property string modelData
                        Layout.minimumWidth: 0
                        Layout.preferredHeight: win.toolbarHeight
                        Layout.preferredWidth: implicitWidth
                        id: sourceButton
                        text: win.narrowLayout && modelData === "All" ? qsTr("All sources") : win.sourceLabel(modelData)
                        leftPadding: win.narrowLayout ? 6 : 8
                        rightPadding: leftPadding
                        contentItem: Label {
                            text: sourceButton.text
                            color: sourceButton.checked ? theme.accent : win.foregroundColor
                            font.bold: sourceButton.checked
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        checkable: true
                        autoExclusive: true
                        checked: win.sourceFilter === modelData
                        enabled: win.browsingEnabled
                        onClicked: win.chooseSource(modelData)
                    }
                }

                Item { Layout.fillWidth: true; visible: win.narrowLayout }
                SecondaryButton {
                    text: qsTr("Reload")
                    visible: win.narrowLayout
                    enabled: win.browsingEnabled
                    Layout.preferredHeight: win.toolbarHeight
                    leftPadding: 8
                    rightPadding: 8
                    onClicked: {
                        win.notice = ""
                        backend.reload()
                    }
                }
            }
            TextField {
                id: search
                Layout.preferredHeight: win.toolbarHeight
                topPadding: 5
                bottomPadding: 5
                Layout.fillWidth: true
                Layout.minimumWidth: 138
                placeholderText: win.searchMode === "Keys" ? qsTr("Search keys")
                    : win.searchMode === "Output" ? qsTr("Search output") : qsTr("Search shortcuts")
                selectByMouse: true
                enabled: win.browsingEnabled
                onTextChanged: win.clearSelection()
                onActiveFocusChanged: {
                    if (activeFocus && keyCapture.active) {
                        keyCapture.active = false
                        win.selectedKey = -1
                    }
                }
            }
            RowLayout {
                spacing: 0

                Repeater {
                    model: [
                        { value: "All", label: qsTr("All"), description: qsTr("Search keys and output") },
                        { value: "Keys", label: qsTr("Keys"), description: qsTr("Search keys") },
                        { value: "Output", label: qsTr("Output"), description: qsTr("Search output") }
                    ]

                    delegate: Button {
                        id: scope
                        required property var modelData
                        text: modelData.label
                        Accessible.name: modelData.description
                        enabled: win.browsingEnabled
                        checkable: true
                        autoExclusive: true
                        checked: win.searchMode === modelData.value
                        horizontalPadding: 10
                        Layout.preferredHeight: win.toolbarHeight
                        Layout.minimumWidth: 0
                        Layout.preferredWidth: win.width < 900 ? (modelData.value === "Output" ? 64 : 48) : implicitWidth
                        topInset: 0
                        bottomInset: 0

                        contentItem: Label {
                            text: scope.text
                            color: scope.checked && scope.enabled ? theme.accent : win.mutedColor
                            font.bold: scope.checked
                            verticalAlignment: Text.AlignVCenter
                            horizontalAlignment: Text.AlignHCenter
                        }
                        background: Rectangle {
                            color: scope.checked || scope.hovered ? "#283438" : win.panelColor
                            border.color: scope.activeFocus ? theme.accent : win.borderColor
                            radius: theme.radius
                        }
                        onClicked: {
                            win.searchMode = modelData.value
                            win.clearSelection()
                            search.forceActiveFocus()
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true
            spacing: 16

            Rectangle {
                visible: !win.compactInspector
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

                        function selectOffset(offset, modifiers) {
                            if (!count)
                                return
                            const index = Math.max(0, Math.min(count - 1, currentIndex + offset))
                            const keys = win.filteredEntries[index].keys
                            if ((modifiers & Qt.ControlModifier) && !(modifiers & Qt.ShiftModifier))
                                win.selectedKeys = keys
                            else
                                win.selectRow(keys, modifiers)
                            positionViewAtIndex(index, ListView.Contain)
                        }

                        Keys.onDownPressed: event => selectOffset(1, event.modifiers)
                        Keys.onUpPressed: event => selectOffset(-1, event.modifiers)
                        Keys.onReturnPressed: {
                            if (win.singleSelected)
                                win.startEditing(win.singleSelected)
                        }

                        delegate: ItemDelegate {
                            id: row
                            required property var modelData
                            width: ListView.view.width
                            height: 58
                            enabled: !win.editing && !keyCapture.active
                            highlighted: win.selection.includes(modelData.keys)
                            onClicked: {
                                win.selectRow(modelData.keys)
                                if (win.narrowLayout)
                                    win.showShortcutPane = true
                                else
                                    list.forceActiveFocus()
                            }
                            onDoubleClicked: {
                                win.startEditing(modelData)
                            }
                            MouseArea {
                                anchors.fill: parent
                                onPressed: mouse => {
                                    mouse.accepted = !!(mouse.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))
                                }
                                onClicked: mouse => {
                                    win.selectRow(row.modelData.keys, mouse.modifiers)
                                    list.forceActiveFocus()
                                }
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
                                    anchors.fill: parent
                                    color: "transparent"
                                    border.color: theme.accent
                                    visible: list.activeFocus && row.ListView.isCurrentItem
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
                                    color: row.highlighted ? theme.accent : win.foregroundColor
                                    font.family: "monospace"
                                    font.pixelSize: 14
                                    elide: Text.ElideRight
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Label {
                                        Layout.fillWidth: true
                                        text: row.modelData.value
                                        textFormat: Text.PlainText
                                        font.pixelSize: 15
                                        // Taller output would push the keys out of the fixed-height row.
                                        maximumLineCount: (row.modelData.tooLong || win.sourceFilter === "All") ? 1 : 2
                                        elide: Text.ElideRight
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        visible: row.modelData.tooLong || win.sourceFilter === "All"
                                        text: row.modelData.tooLong
                                            ? (win.sourceFilter === "All"
                                                ? qsTr("%1 · %2/%3 bytes (skipped by XCompose)")
                                                    .arg(win.sourceLabel(row.modelData.source))
                                                    .arg(row.modelData.byteCount)
                                                    .arg(backend.maxOutputBytes)
                                                : qsTr("%1/%2 bytes — skipped by XCompose")
                                                    .arg(row.modelData.byteCount)
                                                    .arg(backend.maxOutputBytes))
                                            : win.sourceLabel(row.modelData.source)
                                        textFormat: Text.PlainText
                                        color: row.modelData.tooLong ? "#ffa99c" : win.mutedColor
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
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
                visible: !win.narrowLayout || win.compactInspector
                Layout.fillWidth: win.narrowLayout
                Layout.fillHeight: true
                Layout.preferredWidth: win.narrowLayout ? -1 : Math.min(335, win.width * 0.37)
                color: win.panelColor
                border.color: win.borderColor
                radius: theme.radius

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 12
                    visible: !win.editing && !(win.singleSelected && win.singleSelected.editable)

                    Label {
                        Layout.fillWidth: true
                        text: win.selectedEntries.length > 1
                            ? qsTr("%n shortcuts selected", "", win.selectedEntries.length)
                            : win.singleSelected ? qsTr("Read-only shortcut")
                                : list.count ? qsTr("Select a shortcut") : qsTr("No shortcuts to select")
                        font.bold: true
                        font.pixelSize: 20
                    }
                    Muted {
                        Layout.fillWidth: true
                        text: win.selectedEntries.length > 1
                            ? win.canDeleteSelection ? "" : qsTr("Select only personal shortcuts to delete them.")
                            : win.singleSelected ? win.sourceLabel(win.singleSelected.source)
                                : list.count ? qsTr("Click a shortcut to view it. Ctrl-click to select more.")
                                    : search.text ? qsTr("Try a different search or clear the current one.")
                                        : qsTr("Switch sources or create a personal shortcut.")
                        visible: text !== ""
                        wrapMode: Text.WordWrap
                    }
                    Rule { visible: !!win.singleSelected }
                    Label {
                        Layout.fillWidth: true
                        visible: !!win.singleSelected
                        text: win.singleSelected ? win.prettyKeys(win.singleSelected.keys) : ""
                        color: theme.accent
                        font.family: "monospace"
                        font.pixelSize: 15
                        wrapMode: Text.Wrap

                    }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: !!win.singleSelected
                        clip: true

                        TextArea {
                            id: output
                            text: win.singleSelected ? win.singleSelected.value : ""
                            textFormat: TextEdit.PlainText
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextEdit.Wrap
                            font.pixelSize: 17
                            Accessible.name: qsTr("Shortcut output")

                        }
                    }
                    Item { Layout.fillHeight: true; visible: !win.singleSelected }
                    SecondaryButton {
                        visible: !list.count && !!search.text
                        text: qsTr("Clear search")
                        onClicked: search.clear()
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: !!win.singleSelected && win.singleSelected.tooLong
                        text: win.singleSelected
                            ? qsTr("Output is %1 bytes. XCompose skips shortcuts over %2 bytes.")
                                .arg(win.singleSelected.byteCount).arg(backend.maxOutputBytes)
                            : ""
                        textFormat: Text.PlainText
                        color: "#ffa99c"
                        wrapMode: Text.WordWrap
                    }
                    Muted {
                        Layout.fillWidth: true
                        visible: !!win.singleSelected && !win.singleSelected.editable
                        text: qsTr("This shortcut comes from an included file.")
                        wrapMode: Text.WordWrap
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: win.selectedEntries.length > 1

                        SecondaryButton { text: qsTr("Clear selection"); onClicked: win.clearSelection() }
                        Item { Layout.fillWidth: true }
                        DeleteButton { visible: win.canDeleteSelection }
                    }
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: win.height < 600 ? 12 : 18
                    visible: win.editing || !!(win.singleSelected && win.singleSelected.editable)
                    spacing: win.height < 600 ? 5 : 8

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            text: win.creating ? qsTr("New shortcut") : qsTr("Edit shortcut")
                            font.bold: true
                            font.pixelSize: 20
                        }
                        SecondaryButton {
                            text: qsTr("More")
                            enabled: !keyCapture.active || win.selectedKey >= 0
                            onClicked: {
                                keyCapture.active = false
                                keyActions.open()
                            }

                            Menu {
                                id: keyActions
                                y: parent.height
                                MenuItem {
                                    text: qsTr("Remove key")
                                    enabled: win.sequenceKeys.length > 0
                                    onTriggered: win.removeKey()
                                }
                                MenuItem {
                                    text: win.showKeyNames ? qsTr("Hide names") : qsTr("Edit as text")
                                    onTriggered: {
                                        win.showKeyNames = !win.showKeyNames
                                        if (win.showKeyNames)
                                            rawKeys.forceActiveFocus()
                                    }
                                }
                                MenuItem {
                                    text: qsTr("Recheck conflicts")
                                    visible: win.conflictText !== ""
                                    height: visible ? implicitHeight : 0
                                    onTriggered: win.originalKeys ? win.reviewDiskVersion() : backend.reload()
                                }
                            }
                        }
                    }
                    ScrollView {
                        id: editorScroll
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        rightPadding: 10
                        contentWidth: availableWidth
                        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                        ScrollBar.vertical: ScrollBar {
                            x: editorScroll.width - width
                            y: 0
                            width: 7
                            height: editorScroll.height
                            policy: editorScroll.contentHeight > editorScroll.availableHeight
                                ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                        }

                        ColumnLayout {
                            width: editorScroll.availableWidth
                            height: Math.max(implicitHeight, editorScroll.availableHeight)
                            spacing: win.height < 600 ? 5 : 8
                            Label { text: qsTr("Key sequence") }
                            Flickable {
                                id: keyStrip
                                Layout.fillWidth: true
                                Layout.preferredHeight: 37
                                contentWidth: keyChips.width
                                contentHeight: height
                                boundsBehavior: Flickable.StopAtBounds
                                flickableDirection: Flickable.HorizontalFlick
                                clip: true
                                ScrollBar.horizontal: ScrollBar {}

                                Row {
                                    id: keyChips
                                    spacing: 5

                                    Repeater {
                                        model: win.sequenceKeys
                                        delegate: Button {
                                            id: chip
                                            required property int index
                                            required property string modelData
                                            height: 32
                                            topInset: 0
                                            bottomInset: 0
                                            horizontalPadding: 12
                                            text: win.keyLabel(modelData)
                                            Accessible.name: qsTr("Select key %1: %2").arg(index + 1).arg(text)
                                            contentItem: Label {
                                                text: chip.text
                                                color: win.selectedKey === chip.index ? theme.accentForeground : win.foregroundColor
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                            background: Rectangle {
                                                color: win.selectedKey === chip.index ? theme.accent : "#283438"
                                                radius: theme.radius
                                                border.width: chip.activeFocus || win.selectedKey === chip.index ? 1 : 0
                                                border.color: theme.accent
                                            }
                                            onClicked: {
                                                const cancel = win.selectedKey === index && keyCapture.active
                                                win.selectedKey = cancel ? -1 : index
                                                keyCapture.active = !cancel
                                            }
                                        }
                                    }
                                }
                            }
                            Popup {
                                parent: keyStrip
                                y: -height - 4
                                width: keyStrip.width
                                padding: 10
                                popupType: Popup.Item
                                closePolicy: Popup.NoAutoClose
                                visible: win.confirmRepeatedCompose && keyCapture.active && win.selectedKey < 0
                                background: Rectangle {
                                    color: win.panelColor
                                    border.color: theme.accent
                                    radius: theme.radius
                                }
                                contentItem: Label {
                                    text: qsTr("Did you mean to use Compose twice? Press Compose again to add it, or press the next key to continue.")
                                    wrapMode: Text.WordWrap
                                    Accessible.role: Accessible.AlertMessage
                                }
                            }
                            Muted {
                                Layout.fillWidth: true
                                visible: win.height >= 600 || keyCapture.active
                                    || !(win.formError || win.outputLimitText || win.conflictText)
                                Layout.minimumHeight: win.height < 600 ? 20 : 30
                                text: keyCapture.active
                                    ? win.selectedKey >= 0 ? qsTr("Press the replacement key. Esc cancels.")
                                        : qsTr("Press the keys after Compose. Backspace removes the last key.")
                                    : win.selectedKey >= 0 ? qsTr("Choose a replacement from the dropdown.")
                                        : qsTr("Click a key, then press its replacement.")
                                wrapMode: Text.WordWrap
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                SecondaryButton {
                                    id: recordButton
                                    text: keyCapture.active && win.selectedKey >= 0 ? qsTr("Stop capture")
                                        : keyCapture.active ? qsTr("Done")
                                            : win.width < 900 ? qsTr("Record") : qsTr("Record sequence")
                                    onClicked: {
                                        if (keyCapture.active) {
                                            win.finishRecording()
                                            return
                                        }
                                        win.selectedKey = -1
                                        win.beforeRecording = win.sequenceText
                                        win.wasEditingBeforeRecording = win.editing
                                        win.editing = true
                                        win.sequenceText = "Multi_key"
                                        keyCapture.active = true
                                    }
                                }
                                ComboBox {
                                    id: keyPicker
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 100
                                    Layout.preferredHeight: win.height < 600 ? 34 : 40
                                    leftPadding: 12
                                    rightPadding: 32
                                    topPadding: 0
                                    bottomPadding: 0
                                    contentItem: Label {
                                        text: keyPicker.displayText
                                        elide: Text.ElideRight
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    model: win.keyChoices.map(win.keyLabel)
                                    displayText: win.selectedKey >= 0 ? qsTr("Replace key") : qsTr("Add key")
                                    enabled: !keyCapture.active || win.selectedKey >= 0
                                    onPressedChanged: {
                                        if (pressed)
                                            keyCapture.active = false
                                    }
                                    popup.popupType: Popup.Item
                                    popup.height: Math.max(100, Math.min(280,
                                        win.height - keyPicker.mapToItem(Overlay.overlay, 0, keyPicker.height).y - 12))
                                    popup.y: keyPicker.height + 4
                                    popup.background: Rectangle {
                                        color: "#263236"
                                        border.color: win.borderColor
                                        radius: theme.radius
                                    }
                                    onActivated: index => {
                                        win.putKey(win.keyChoices[index])
                                        currentIndex = -1
                                    }
                                }
                            }
                            TextField {
                                id: rawKeys
                                Layout.fillWidth: true
                                visible: win.showKeyNames
                                enabled: !keyCapture.active
                                text: win.sequenceText
                                font.family: "monospace"
                                selectByMouse: true
                                Accessible.name: qsTr("XCompose key names")
                                onTextEdited: {
                                    win.editing = true
                                    win.sequenceText = text
                                    win.selectedKey = -1
                                    win.formError = ""
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Label { Layout.fillWidth: true; text: qsTr("Output text") }
                                Label {
                                    text: qsTr("%1 / %2 bytes").arg(win.outputBytes).arg(backend.maxOutputBytes)
                                    textFormat: Text.PlainText
                                    font.pixelSize: 12
                                    font.bold: win.outputOverLimit
                                    color: win.outputOverLimit ? "#ffa99c"
                                        : win.outputBytes >= backend.maxOutputBytes - 30 ? "#f2ce86"
                                            : win.mutedColor
                                    ToolTip.visible: byteCountHover.hovered
                                    ToolTip.text: win.outputCharacters !== win.outputBytes
                                        ? qsTr("%1 characters (%2 of %3 UTF-8 bytes)")
                                            .arg(win.outputCharacters).arg(win.outputBytes).arg(backend.maxOutputBytes)
                                        : qsTr("%1 of %2 UTF-8 bytes")
                                            .arg(win.outputBytes).arg(backend.maxOutputBytes)
                                    HoverHandler { id: byteCountHover }
                                }
                            }
                            ScrollView {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.minimumHeight: win.height < 600 ? 48 : 72
                                clip: true

                                TextArea {
                                    id: replacement
                                    property string initialText: ""
                                    readOnly: keyCapture.active
                                    textFormat: TextEdit.PlainText
                                    wrapMode: TextEdit.Wrap
                                    selectByMouse: true
                                    objectName: "shortcutOutput"
                                    Accessible.name: qsTr("Output text")
                                    onTextChanged: {
                                        if (!win.loadingDraft && (win.editing || (win.singleSelected && win.singleSelected.editable))) {
                                            if (text !== initialText)
                                                win.editing = true
                                            if (!win.diskReviewPending)
                                                win.formError = ""
                                        }
                                        if (win.autoSaveReady)
                                            saveDelay.restart()
                                    }
                                    onActiveFocusChanged: {
                                        if (activeFocus && keyCapture.active)
                                            win.finishRecording()
                                    }
                                }
                            }
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: win.formError || win.outputLimitText || win.conflictText
                        textFormat: Text.PlainText
                        color: win.formError || win.outputOverLimit || win.likelySaveConflict ? "#ffa99c" : "#f2ce86"
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        ToolTip.visible: conflictHover.hovered
                        ToolTip.text: text
                        HoverHandler { id: conflictHover }
                    }
                    RowLayout {
                        Layout.fillWidth: true

                        Button {
                            text: qsTr("Cancel")
                            visible: win.editing
                            onClicked: {
                                keyCapture.active = false
                                if (win.dirty)
                                    discard.open()
                                else
                                    win.endEditing()
                            }
                        }
                        Item { Layout.fillWidth: true }
                        DeleteButton { visible: !win.editing && win.canDeleteSelection }
                        PrimaryButton {
                            text: win.diskReviewPending ? qsTr("Review changes") : qsTr("Save shortcut")
                            visible: win.editing
                            enabled: win.dirty && !keyCapture.active && (!win.outputOverLimit || win.diskReviewPending)
                            onClicked: win.save()
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: win.narrowLayout && !win.compactInspector && win.selectedEntries.length > 1
            Muted {
                Layout.fillWidth: true
                text: win.canDeleteSelection ? qsTr("%n shortcuts selected", "", win.selectedEntries.length)
                    : qsTr("Select only personal shortcuts to delete them.")
                elide: Text.ElideRight
            }
            SecondaryButton { text: qsTr("Clear selection"); onClicked: win.clearSelection() }
            DeleteButton { visible: win.canDeleteSelection }
        }

        Frame {
            id: applyPrompt
            Layout.fillWidth: true
            property bool shown: false
            visible: shown && (win.browsingEnabled || backend.applying)
            padding: 8
            function open() { shown = true }
            function close() { shown = false }

            background: Rectangle {
                color: win.panelColor
                border.color: win.borderColor
                radius: theme.radius
            }
            RowLayout {
                anchors.fill: parent
                spacing: 8
                BusyIndicator {
                    Layout.preferredWidth: 24
                    Layout.preferredHeight: 24
                    visible: running
                    running: backend.applying
                }
                Label {
                    Layout.fillWidth: true
                    text: backend.applyError || (backend.applying ? qsTr("Restarting XCompose…")
                        : qsTr("Restart XCompose to apply saved changes."))
                    textFormat: Text.PlainText
                    color: backend.applyError ? "#ffa99c" : win.foregroundColor
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
                SecondaryButton {
                    text: qsTr("Later")
                    enabled: !backend.applying
                    onClicked: applyPrompt.close()
                }
                PrimaryButton {
                    text: qsTr("Apply now")
                    enabled: !backend.applying && !win.editing && !keyCapture.active
                    onClicked: win.applySavedChanges()
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 16

            Muted { text: list.count === 1 ? qsTr("1 shortcut") : qsTr("%n shortcuts", "", list.count) }
            Label {
                Layout.fillWidth: true
                text: win.notice || backend.error || win.oversizedSummary
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: (backend.error && !win.notice) || (win.notice && win.notice === backend.actionError)
                    || (!win.notice && !backend.error && win.oversizedSummary !== "")
                    ? "#ffa99c" : win.mutedColor
                ToolTip.visible: statusHover.hovered && text !== ""
                ToolTip.text: text
                HoverHandler { id: statusHover }
            }
            SecondaryButton {
                text: win.appliedRevision !== win.composeRevision ? qsTr("Apply changes") : qsTr("Apply to XCompose")
                Layout.preferredHeight: win.toolbarHeight
                visible: backend.canApply && !applyPrompt.visible && win.browsingEnabled
                    && (!settings.autoApply || win.composeRevision !== win.appliedRevision || !!backend.applyError)
                onClicked: applyPrompt.open()
            }
        }
    }


    EditorDialog {
        id: preferences
        onAboutToShow: backend.refreshTrayIcon()
        width: Math.min(420, win.width - 28)
        title: qsTr("Settings")
        contentItem: ColumnLayout {
            Switch {
                text: qsTr("Show tray icon")
                enabled: !!backend.trayIcon.available && !backend.trayIcon.busy
                checked: !!backend.trayIcon.enabled
                onToggled: backend.setTrayIcon(checked)
            }
            Muted {
                Layout.fillWidth: true
                visible: !!backend.trayIcon.error || (!backend.trayIcon.available && !backend.trayIcon.busy)
                text: backend.trayIcon.error || qsTr("Requires the OmaXCompose plugin on Omarchy.")
                wrapMode: Text.WordWrap
            }
            Switch {
                text: qsTr("Autosave shortcuts")
                checked: settings.autoSave
                onToggled: settings.autoSave = checked
            }
            Muted {
                Layout.fillWidth: true
                text: qsTr("Save complete shortcuts after you pause. Overrides still need an explicit save.")
                wrapMode: Text.WordWrap
            }
            Switch {
                text: qsTr("Automatically apply saved changes")
                checked: settings.autoApply
                enabled: backend.canApply
                onToggled: {
                    settings.autoApply = checked
                    if (checked && win.composeRevision !== win.appliedRevision) {
                        applyPrompt.close()
                        applyDelay.restart()
                    }
                }
            }
            Muted {
                Layout.fillWidth: true
                text: backend.canApply ? qsTr("Restart XCompose after saving or deleting shortcuts.")
                    : qsTr("Automatic apply requires Omarchy.")
                wrapMode: Text.WordWrap
            }
        }
        footer: RowLayout {
            Item { Layout.fillWidth: true }
            SecondaryButton {
                text: qsTr("Close")
                Layout.preferredHeight: win.dialogButtonHeight
                Layout.rightMargin: 16
                Layout.bottomMargin: 10
                onClicked: preferences.close()
            }
        }
    }

    EditorDialog {
        id: diskReview
        property var diskEntry: null
        width: Math.min(460, win.width - 28)
        title: qsTr("Shortcut changed on disk")
        onOpened: reviewBack.forceActiveFocus()
        contentItem: Label {
            text: diskReview.diskEntry
                ? qsTr("Current output: %1").arg(diskReview.diskEntry.value)
                : qsTr("The original shortcut was removed. You can save your draft as a new shortcut.")
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            maximumLineCount: 5
            elide: Text.ElideRight
        }
        footer: RowLayout {
            Item { Layout.fillWidth: true }
            SecondaryButton {
                id: reviewBack
                text: qsTr("Back")
                Layout.preferredHeight: win.dialogButtonHeight
                Layout.bottomMargin: 10
                onClicked: diskReview.reject()
            }
            SecondaryButton {
                text: diskReview.diskEntry ? qsTr("Use disk version") : qsTr("Discard draft")
                Layout.preferredHeight: win.dialogButtonHeight
                Layout.bottomMargin: 10
                onClicked: {
                    diskReview.reject()
                    win.diskReviewPending = false
                    win.endEditing()
                }
            }
            PrimaryButton {
                Layout.rightMargin: 16
                Layout.preferredHeight: win.dialogButtonHeight
                Layout.bottomMargin: 10
                text: qsTr("Keep my draft")
                onClicked: diskReview.accept()
            }
        }
        onAccepted: {
            if (!diskEntry) {
                win.originalKeys = ""
                win.creating = true
            } else {
                replacement.initialText = diskEntry.value
            }
            win.diskReviewPending = false
            win.formError = ""
        }
    }

    EditorDialog {
        id: confirmDelete
        property var entries: []
        width: Math.min(380, win.width - 28)
        title: entries.length === 1 ? qsTr("Delete shortcut?") : qsTr("Delete selected shortcuts?")
        onOpened: cancelDelete.forceActiveFocus()
        footer: RowLayout {
            Item { Layout.fillWidth: true }
            SecondaryButton {
                id: cancelDelete
                text: qsTr("Cancel")
                Layout.preferredHeight: win.dialogButtonHeight
                Layout.bottomMargin: 10
                onClicked: confirmDelete.reject()
            }
            SecondaryButton {
                id: deleteConfirmed
                text: confirmDelete.entries.length === 1 ? qsTr("Delete shortcut") : qsTr("Delete shortcuts")
                Layout.rightMargin: 16
                Layout.preferredHeight: win.dialogButtonHeight
                Layout.bottomMargin: 10
                Material.foreground: "#ffd9d3"
                background: Rectangle {
                    radius: theme.radius
                    color: parent.down ? "#a2443b" : "#823730"
                    border.color: deleteConfirmed.activeFocus ? theme.accent : "transparent"
                }
                onClicked: confirmDelete.accept()
            }
        }
        onAccepted: win.remove(entries)

        contentItem: Label {
            text: confirmDelete.entries.length === 1
                ? qsTr("Remove %1 from your personal Compose file.").arg(win.prettyKeys(confirmDelete.entries[0].keys))
                : qsTr("Remove %n selected shortcuts from your personal Compose file.", "", confirmDelete.entries.length)
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
    }

    EditorDialog {
        id: discard
        property bool closeWindow: false
        width: Math.min(360, win.width - 28)
        title: qsTr("Discard unsaved changes?")
        onOpened: keepEditing.forceActiveFocus()
        contentItem: Label {
            text: qsTr("Changes to this shortcut will be lost.")
            wrapMode: Text.WordWrap
        }
        footer: RowLayout {
            Item { Layout.fillWidth: true }
            SecondaryButton {
                id: keepEditing
                text: qsTr("Keep editing")
                Layout.preferredHeight: win.dialogButtonHeight
                Layout.bottomMargin: 10
                onClicked: discard.reject()
            }
            SecondaryButton {
                id: discardConfirmed
                text: qsTr("Discard")
                Layout.rightMargin: 16
                Layout.preferredHeight: win.dialogButtonHeight
                Layout.bottomMargin: 10
                Material.foreground: "#ffd9d3"
                background: Rectangle {
                    radius: theme.radius
                    color: parent.down ? "#a2443b" : "#823730"
                    border.color: discardConfirmed.activeFocus ? theme.accent : "transparent"
                }
                onClicked: discard.accept()
            }
        }
        onAccepted: {
            win.endEditing()
            if (closeWindow)
                win.close()
        }
        onClosed: closeWindow = false
    }

    EditorDialog {
        id: help
        width: Math.min(360, win.width - 28)
        title: qsTr("Keyboard shortcuts")
        footer: RowLayout {
            Item { Layout.fillWidth: true }
            SecondaryButton {
                text: qsTr("Close")
                Layout.rightMargin: 16
                Layout.preferredHeight: win.dialogButtonHeight
                Layout.bottomMargin: 10
                onClicked: help.close()
            }
        }

        ColumnLayout {
            GridLayout {
                columns: 2
                columnSpacing: 16
                Label { text: "Ctrl+F" }
                Label { text: qsTr("Search shortcuts") }
                Label { text: "Ctrl+N" }
                Label { text: qsTr("New shortcut") }
                Label { text: "Ctrl+S" }
                Label { text: qsTr("Save shortcut") }
                Label { text: qsTr("Enter") }
                Label { text: qsTr("Edit selected shortcut") }
                Label { text: qsTr("Delete") }
                Label { text: qsTr("Delete selected shortcuts") }
                Label { text: qsTr("Shift+Delete") }
                Label { text: qsTr("Delete without confirmation") }
                Label { text: qsTr("Esc") }
                Label { text: qsTr("Cancel editing or clear search") }
                Label { text: "?" }
                Label { text: qsTr("Show keyboard shortcuts") }
                Label { text: "Q" }
                Label { text: qsTr("Quit when browsing") }
            }
        }
    }
}
