pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: root

    // Injected by C++: read(url) -> html, write(url, html) -> bool, error, name(url) -> basename.
    required property var files

    // Word mode edits DOCX pages through OfficeView; HTML mode keeps the rich text draft editor.
    property bool wordMode: false
    property url currentUrl
    property var pendingAction: null
    property var afterSave: null
    property bool closeConfirmed: false
    property bool hasDocument: false
    property string ribbonTab: "home"
    property string flashText: ""

    // Replacing the entire HTML document can reset Qt's dirty flag silently.
    // Explicitly reset our mirror on replace/save and follow edits and undo via the signal.
    property bool htmlModified: false
    readonly property bool modified: wordMode ? office.modified : htmlModified
    Connections {
        target: editor.textDocument
        function onModifiedChanged() { root.htmlModified = editor.textDocument.modified }
    }
    function markHtmlClean() {
        editor.textDocument.modified = false
        htmlModified = false
    }
    readonly property string documentName: currentUrl.toString() === "" ? qsTr("Untitled")
                                                                       : files.name(currentUrl)
    readonly property var zoomSteps: [0.25, 0.33, 0.5, 0.67, 0.75, 0.9, 1, 1.1, 1.25, 1.5, 1.75, 2, 2.5, 3]

    font.family: "Segoe UI"
    font.pixelSize: 13
    width: Math.min(1180, Screen.desktopAvailableWidth - 48)
    height: Math.min(820, Screen.desktopAvailableHeight - 80)
    minimumWidth: 480
    minimumHeight: 360
    visible: true
    title: (modified ? "• " : "") + documentName + " — " + Qt.application.name
    color: OpenWordsTheme.desk

    palette.window: "white"
    palette.windowText: OpenWordsTheme.ink
    palette.button: "white"
    palette.buttonText: OpenWordsTheme.ink
    palette.highlight: OpenWordsTheme.blue
    palette.highlightedText: "#ffffff"
    palette.mid: OpenWordsTheme.line
    palette.midlight: "#eef2f8"
    palette.placeholderText: OpenWordsTheme.muted

    function hasSuffix(url, suffix) {
        return url.toString().toLowerCase().endsWith(suffix)
    }

    function isHtml(url) {
        return hasSuffix(url, ".html")
    }

    function isDocx(url) {
        return hasSuffix(url, ".docx")
    }

    function showError(text, detail) {
        errorDialog.text = text
        errorDialog.informativeText = detail || ""
        errorDialog.open()
    }

    // Shows a short note in the status bar for failures that do not need a dialog.
    function flash(text) {
        flashText = text
        flashTimer.restart()
    }

    function focusDocument() {
        if (errorDialog.visible)
            return
        if (wordMode)
            office.forceActiveFocus()
        else
            editor.forceActiveFocus()
    }

    // Runs action now, or after the user saves or discards unsaved changes.
    function confirmThen(action) {
        if (!modified) {
            action()
            return
        }
        pendingAction = action
        unsavedDialog.open()
    }

    function syncDialogFile(dialog, url) {
        if (url.toString() !== "")
            dialog.selectedFile = url
        else
            dialog.currentFiles = []
    }

    function showHtml(html, url) {
        if (wordMode)
            office.closeDocument()
        searching = false
        wordMode = false
        editor.text = html
        currentUrl = url
        syncDialogFile(saveDialog, currentUrl)
        syncDialogFile(pdfDialog, Qt.url(""))
        markHtmlClean()
        editor.cursorPosition = 0
        hasDocument = true
        focusDocument()
    }

    function showWord(url) {
        if (!wordMode) {
            editor.text = ""
            markHtmlClean()
        }
        searching = false
        wordMode = true
        currentUrl = url
        syncDialogFile(saveDialog, currentUrl)
        syncDialogFile(pdfDialog, isDocx(currentUrl)
            ? Qt.url(currentUrl.toString().replace(/\.docx$/i, ".pdf"))
            : Qt.url(""))
        hasDocument = true
        focusDocument()
    }

    // New documents use Word when LibreOffice is available and fall back to an HTML draft.
    function newDocument() {
        if (office.available) {
            if (office.create()) {
                showWord("")
                return
            }
            flash(qsTr("Could not create a Word document: %1").arg(office.error))
        }
        newHtmlDocument()
    }

    function newHtmlDocument() {
        showHtml("", "")
    }

    // Opens a .docx document or an .html draft; also called by C++ for a startup path.
    function load(url) {
        if (isDocx(url)) {
            if (!office.available) {
                showError(qsTr("Word documents need LibreOffice."),
                          qsTr("LibreOffice was not found. Only .html drafts can be opened."))
                return false
            }
            if (!office.open(url)) {
                showError(qsTr("Could not open %1.").arg(files.name(url)), office.error)
                return false
            }
            showWord(url)
            return true
        }
        if (!isHtml(url)) {
            showError(office.available ? qsTr("Open a .docx document or an .html draft.")
                                       : qsTr("Only .html documents can be opened."), url.toString())
            return false
        }
        const html = files.read(url)
        if (files.error !== "") {
            showError(qsTr("Could not open %1.").arg(files.name(url)), files.error)
            return false
        }
        showHtml(html, url)
        return true
    }

    function writeTo(url) {
        if (wordMode) {
            if (!isDocx(url)) {
                showError(qsTr("Word documents are saved as .docx files."), url.toString())
                return false
            }
            if (!office.save(url)) {
                showError(qsTr("Could not save %1.").arg(files.name(url)),
                          office.error !== "" ? office.error : qsTr("The file could not be written."))
                return false
            }
            currentUrl = url
            return true
        }
        if (!isHtml(url)) {
            showError(qsTr("Save this draft as an .html document."), url.toString())
            return false
        }
        if (!files.write(url, editor.text)) {
            showError(qsTr("Could not save %1.").arg(files.name(url)),
                      files.error !== "" ? files.error : qsTr("The file could not be written."))
            return false
        }
        currentUrl = url
        markHtmlClean()
        return true
    }

    function save(next) {
        if (currentUrl.toString() === "") {
            saveAs(next)
        } else if (writeTo(currentUrl) && next) {
            next()
        }
    }

    function saveAs(next) {
        afterSave = next || null
        syncDialogFile(saveDialog, currentUrl)
        saveDialog.open()
    }

    function exportPdf() {
        syncDialogFile(pdfDialog, isDocx(currentUrl)
            ? Qt.url(currentUrl.toString().replace(/\.docx$/i, ".pdf"))
            : Qt.url(""))
        pdfDialog.open()
    }

    function writePdf(url) {
        if (!hasSuffix(url, ".pdf")) {
            showError(qsTr("PDF exports need a .pdf file name."), url.toString())
        } else if (!office.exportPdf(url)) {
            showError(qsTr("Could not export %1.").arg(files.name(url)), office.error)
        } else {
            flash(qsTr("Exported %1.").arg(files.name(url)))
            focusDocument()
        }
    }

    // Sends a named command to the Word view, or runs the HTML editor's equivalent.
    function apply(command, html) {
        if (wordMode) {
            if (!office.command(command))
                flash(office.error !== "" ? office.error : qsTr("That command is not available here."))
        } else if (html) {
            html()
        }
        focusDocument()
    }

    function applyFontSize(points) {
        if (wordMode) {
            if (!office.setFontSize(points))
                flash(office.error !== "" ? office.error : qsTr("Could not change the font size."))
        } else {
            editor.cursorSelection.font.pointSize = points
        }
        focusDocument()
    }

    function insertTable(rows, columns) {
        if (!office.insertTable(rows, columns))
            showError(qsTr("Could not insert the table."), office.error)
        else
            focusDocument()
    }

    function insertImage(url) {
        if (!office.insertImage(url))
            showError(qsTr("Could not insert %1.").arg(files.name(url)), office.error)
        else
            focusDocument()
    }

    function resizeImage(factor) {
        if (!office.resizeImage(factor))
            flash(office.error !== "" ? office.error : qsTr("Select a picture to resize it."))
        focusDocument()
    }

    function setZoom(value) {
        office.zoom = Math.max(0.25, Math.min(3, value))
    }

    function stepZoom(direction) {
        const current = office.zoom
        let next = direction > 0 ? 3 : 0.25
        for (const step of zoomSteps) {
            if (direction > 0 && step > current + 0.005) {
                next = step
                break
            }
            if (direction < 0 && step < current - 0.005)
                next = step
        }
        setZoom(next)
    }

    function fitWidth() {
        if (office.contentWidth > 0)
            setZoom(office.zoom * (office.width - 24) / office.contentWidth)
    }

    function visibleTabs() {
        return [homeTab, insertTab, viewTab, tableTab, pictureTab].filter(tab => tab.visible)
    }

    function focusRibbon() {
        const tabs = visibleTabs()
        const tab = tabs.find(tab => tab.current) || tabs[0]
        tab.forceActiveFocus(Qt.TabFocusReason)
    }

    function stepTab(delta) {
        const tabs = visibleTabs()
        const index = (tabs.findIndex(tab => tab.current) + delta + tabs.length) % tabs.length
        goTab(tabs[index].key)
        tabs[index].forceActiveFocus(Qt.TabFocusReason)
    }

    function focusPanel() {
        const panel = panels.children[panels.currentIndex]
        const next = panel ? panel.nextItemInFocusChain(true) : null
        if (next)
            next.forceActiveFocus(Qt.TabFocusReason)
    }

    onWordModeChanged: ribbonTab = "home"
    Connections {
        target: office
        function onChanged() {
            if ((root.ribbonTab === "table" && !office.inTable) ||
                (root.ribbonTab === "picture" && !office.imageSelected)) root.ribbonTab = "home"
        }
        function onSearchMissed() { root.searchNote = qsTr("No matches") }
    }

    onClosing: function(close) {
        if (modified && !closeConfirmed) {
            close.accepted = false
            confirmThen(function() {
                closeConfirmed = true
                root.close()
            })
        }
    }

    Rectangle {
        anchors.fill: parent
        z: 10; visible: !root.hasDocument
        color: OpenWordsTheme.desk
        Label { anchors.centerIn: parent; text: qsTr("Opening document…"); color: OpenWordsTheme.muted }
    }

    // Deferred so a startup load(url) from C++ replaces the default blank document.
    Component.onCompleted: Qt.callLater(function() {
        if (!root.hasDocument)
            root.newDocument()
    })

    Timer {
        id: flashTimer
        interval: 6000
        onTriggered: root.flashText = ""
    }

    Action {
        id: newAction
        text: qsTr("&New")
        shortcut: StandardKey.New
        onTriggered: root.confirmThen(root.newDocument)
    }
    Action {
        id: newHtmlAction
        text: qsTr("New &HTML Draft")
        shortcut: "Ctrl+Shift+N"
        onTriggered: root.confirmThen(root.newHtmlDocument)
    }
    Action {
        id: openAction
        text: qsTr("&Open…")
        shortcut: StandardKey.Open
        onTriggered: root.confirmThen(function() { openDialog.open() })
    }
    Action {
        id: saveAction
        text: qsTr("&Save")
        shortcut: StandardKey.Save
        onTriggered: root.save()
    }
    Action {
        id: saveAsAction
        text: qsTr("Save &As…")
        shortcut: StandardKey.SaveAs
        onTriggered: root.saveAs()
    }
    Action {
        id: exportPdfAction
        text: qsTr("&Export as PDF…")
        enabled: root.wordMode
        onTriggered: root.exportPdf()
    }
    Action {
        id: quitAction
        text: qsTr("E&xit")
        shortcut: "Ctrl+Q"
        onTriggered: root.close()
    }

    // Edit commands have no shortcuts here: both editors handle these keys and the clipboard themselves.
    Action {
        id: undoAction
        text: qsTr("&Undo")
        enabled: root.wordMode ? root.fmt.Undo !== "disabled" : editor.canUndo
        onTriggered: root.apply("Undo", function() { editor.undo() })
    }
    Action {
        id: redoAction
        text: qsTr("&Redo")
        enabled: root.wordMode ? root.fmt.Redo !== "disabled" : editor.canRedo
        onTriggered: root.apply("Redo", function() { editor.redo() })
    }
    Action {
        id: cutAction
        text: qsTr("Cu&t")
        enabled: root.wordMode || editor.selectedText !== ""
        onTriggered: root.apply("Cut", function() { editor.cut() })
    }
    Action {
        id: copyAction
        text: qsTr("&Copy")
        enabled: root.wordMode || editor.selectedText !== ""
        onTriggered: root.apply("Copy", function() { editor.copy() })
    }
    Action {
        id: pasteAction
        text: qsTr("&Paste")
        enabled: root.wordMode || editor.canPaste
        onTriggered: root.apply("Paste", function() { editor.paste() })
    }
    Action {
        id: selectAllAction
        text: qsTr("Select &All")
        onTriggered: root.apply("SelectAll", function() { editor.selectAll() })
    }

    Action {
        id: boldAction
        text: qsTr("&Bold")
        shortcut: StandardKey.Bold
        checked: root.wordMode ? root.fmt.Bold === "true" : editor.cursorSelection.font.bold
        onTriggered: root.apply("Bold", function() {
            editor.cursorSelection.font.bold = !editor.cursorSelection.font.bold
        })
    }
    Action {
        id: italicAction
        text: qsTr("&Italic")
        shortcut: StandardKey.Italic
        checked: root.wordMode ? root.fmt.Italic === "true" : editor.cursorSelection.font.italic
        onTriggered: root.apply("Italic", function() {
            editor.cursorSelection.font.italic = !editor.cursorSelection.font.italic
        })
    }
    Action {
        id: underlineAction
        text: qsTr("&Underline")
        shortcut: StandardKey.Underline
        checked: root.wordMode ? root.fmt.Underline === "true" : editor.cursorSelection.font.underline
        onTriggered: root.apply("Underline", function() {
            editor.cursorSelection.font.underline = !editor.cursorSelection.font.underline
        })
    }
    Action {
        id: alignLeftAction
        text: qsTr("Align &Left")
        shortcut: "Ctrl+L"
        checked: root.wordMode ? root.fmt.LeftPara === "true" : (editor.cursorSelection.alignment & Qt.AlignHorizontal_Mask) === Qt.AlignLeft
        onTriggered: root.apply("LeftPara", function() { editor.cursorSelection.alignment = Qt.AlignLeft })
    }
    Action {
        id: alignCenterAction
        text: qsTr("&Center")
        shortcut: "Ctrl+E"
        checked: root.wordMode ? root.fmt.CenterPara === "true" : (editor.cursorSelection.alignment & Qt.AlignHorizontal_Mask) === Qt.AlignHCenter
        onTriggered: root.apply("CenterPara", function() { editor.cursorSelection.alignment = Qt.AlignHCenter })
    }
    Action {
        id: alignRightAction
        text: qsTr("Align &Right")
        shortcut: "Ctrl+R"
        checked: root.wordMode ? root.fmt.RightPara === "true" : (editor.cursorSelection.alignment & Qt.AlignHorizontal_Mask) === Qt.AlignRight
        onTriggered: root.apply("RightPara", function() { editor.cursorSelection.alignment = Qt.AlignRight })
    }
    Action {
        id: justifyAction
        text: qsTr("&Justify")
        shortcut: "Ctrl+J"
        checked: root.wordMode ? root.fmt.JustifyPara === "true" : (editor.cursorSelection.alignment & Qt.AlignHorizontal_Mask) === Qt.AlignJustify
        onTriggered: root.apply("JustifyPara", function() { editor.cursorSelection.alignment = Qt.AlignJustify })
    }
    Action {
        id: bulletsAction
        checked: root.fmt.DefaultBullet === "true"
        text: qsTr("&Bullets")
        enabled: root.wordMode
        onTriggered: root.apply("DefaultBullet")
    }
    Action {
        id: numberingAction
        checked: root.fmt.DefaultNumbering === "true"
        text: qsTr("&Numbering")
        enabled: root.wordMode
        onTriggered: root.apply("DefaultNumbering")
    }

    Action {
        id: insertTableAction
        text: qsTr("&Table…")
        enabled: root.wordMode
        onTriggered: tableDialog.open()
    }
    Action {
        id: insertPictureAction
        text: qsTr("&Picture…")
        enabled: root.wordMode
        onTriggered: imageDialog.open()
    }
    Action {
        id: pageBreakAction
        text: qsTr("Page &Break")
        shortcut: "Ctrl+Return"
        enabled: root.wordMode
        onTriggered: root.apply("InsertPagebreak")
    }

    // The ribbon exposes these commands when the selection supports them.
    Action {
        id: rowAfterAction
        text: qsTr("Insert Row &Below")
        enabled: root.wordMode
        onTriggered: root.apply("InsertRowsAfter")
    }
    Action {
        id: columnAfterAction
        text: qsTr("Insert Column &Right")
        enabled: root.wordMode
        onTriggered: root.apply("InsertColumnsAfter")
    }
    Action {
        id: deleteRowsAction
        text: qsTr("Delete R&ows")
        enabled: root.wordMode
        onTriggered: root.apply("DeleteRows")
    }
    Action {
        id: deleteColumnsAction
        text: qsTr("Delete &Columns")
        enabled: root.wordMode
        onTriggered: root.apply("DeleteColumns")
    }
    Action {
        id: deleteTableAction
        text: qsTr("&Delete Table")
        enabled: root.wordMode
        onTriggered: root.apply("DeleteTable")
    }
    Action {
        id: shrinkPictureAction
        text: qsTr("Make Picture &Smaller")
        enabled: root.wordMode
        onTriggered: root.resizeImage(0.9)
    }
    Action {
        id: growPictureAction
        text: qsTr("Make Picture &Larger")
        enabled: root.wordMode
        onTriggered: root.resizeImage(1.1)
    }
    Action {
        id: scalePictureAction
        text: qsTr("Picture Si&ze…")
        enabled: root.wordMode
        onTriggered: scaleDialog.open()
    }

    Action {
        id: zoomInAction
        text: qsTr("Zoom &In")
        shortcut: StandardKey.ZoomIn
        enabled: root.wordMode && office.zoom < 3
        onTriggered: root.stepZoom(1)
    }
    Action {
        id: zoomOutAction
        text: qsTr("Zoom &Out")
        shortcut: StandardKey.ZoomOut
        enabled: root.wordMode && office.zoom > 0.25
        onTriggered: root.stepZoom(-1)
    }
    Action {
        id: actualSizeAction
        text: qsTr("&Actual Size")
        shortcut: "Ctrl+0"
        enabled: root.wordMode
        onTriggered: root.setZoom(1)
    }
    Action {
        id: fitWidthAction
        text: qsTr("Fit &Width")
        enabled: root.wordMode
        onTriggered: root.fitWidth()
    }

    // Ctrl+= zooms in on keyboards where Ctrl++ needs Shift.
    Shortcut {
        sequence: "Ctrl+="
        enabled: zoomInAction.enabled
        onActivated: zoomInAction.trigger()
    }

    // F6 moves between the document and the ribbon; Escape in the ribbon returns to the document.
    Shortcut {
        sequence: "F6"
        onActivated: ribbon.activeFocus ? root.focusDocument() : root.focusRibbon()
    }

    property bool showRuler: false
    property bool collapsed: false
    property bool searching: false
    property string searchNote: ""
    readonly property var fmt: office.formatting
    readonly property bool narrow: width < 760
    readonly property string familyName: wordMode ? (fmt.CharFontName || "") : editor.cursorSelection.font.family
    readonly property string pointLabel: wordMode ? (fmt.FontHeight || "") :
        (editor.cursorSelection.font.pointSize > 0 ? String(editor.cursorSelection.font.pointSize) : "")
    function check(ok) {
        if (!ok) flash(office.error || qsTr("This command is unavailable here."))
        focusDocument()
    }
    function toggleFind() {
        searching = !searching
        if (searching) { query.forceActiveFocus(); query.selectAll() }
        else focusDocument()
    }
    function find(back) {
        const needle = query.text
        searchNote = ""
        if (!needle) return
        if (wordMode) {
            if (!office.findText(needle, back)) searchNote = qsTr("Search unavailable")
        } else {
            const body = editor.getText(0, editor.length).toLowerCase()
            const term = needle.toLowerCase()
            let pos = back ? (editor.selectionStart ? body.lastIndexOf(term, editor.selectionStart-1) : -1)
                           : body.indexOf(term, editor.selectionEnd)
            if (pos < 0) pos = back ? body.lastIndexOf(term) : body.indexOf(term)
            if (pos < 0) searchNote = qsTr("No matches")
            else editor.select(pos, pos + needle.length)
        }
    }
    function chooseStyle(name) { check(office.setStyle(name)) }
    function chooseColor(button, marker) {
        colors.marker = marker
        colors.openBelow(button)
    }
    function inkFor(name, fallback) {
        if (!wordMode)
            return name === "Color" ? editor.cursorSelection.color : fallback
        const raw = fmt[name]
        if (raw === undefined || raw === null || raw === "")
            return fallback
        const value = Number(raw)
        return Number.isInteger(value) && value >= 0 ? "#" + value.toString(16).padStart(6,"0") : fallback
    }
    function goTab(key) { ribbonTab = key; collapsed = false }
    Action { id: findAction; text: qsTr("Find"); shortcut: StandardKey.Find; onTriggered: root.toggleFind() }
    Action { id: foldAction; text: root.collapsed ? qsTr("Show ribbon") : qsTr("Hide ribbon"); shortcut: "Ctrl+F1"; onTriggered: root.collapsed = !root.collapsed }
    Action { id: strikeAction; text: qsTr("Strikethrough"); checked: root.wordMode ? root.fmt.Strikeout === "true" : editor.cursorSelection.font.strikeout
        onTriggered: root.apply("Strikeout", function() { editor.cursorSelection.font.strikeout = !editor.cursorSelection.font.strikeout }) }
    Shortcut { sequence: "Alt+F"; onActivated: fileMenu.open() }
    Shortcut { sequence: "Shift+F10"; onActivated: editMenu.popup() }

    component Tab: Tool {
        id: tab
        required property string key
        readonly property bool current: root.ribbonTab === key
        selected: current
        font.pixelSize: 14
        font.weight: current ? Font.DemiBold : Font.Normal
        leftPadding: root.narrow ? 5 : 9
        implicitWidth: implicitContentWidth + (root.narrow ? 14 : 30)
        implicitHeight: 38
        background: Rectangle {
            radius: 5; color: tab.hovered ? "#e0e7f2" : "transparent"
            border.width: tab.visualFocus ? 1 : 0; border.color: OpenWordsTheme.blue
            Rectangle {
                anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter
                width: tab.current ? tab.implicitContentWidth + 6 : 0
                height: 3; radius: 2; color: OpenWordsTheme.blue
                Behavior on width { NumberAnimation { duration: 130 } }
            }
        }
        onClicked: root.goTab(key)
        Keys.onLeftPressed: root.stepTab(-1)
        Keys.onRightPressed: root.stepTab(1)
        Keys.onDownPressed: { root.collapsed = false; root.focusPanel() }
    }
    component Group: Column {
        id: group
        required property string caption
        default property alias tools: body.data
        spacing: 3
        Item {
            id: body
            width: Math.max(0, ...children.map(item => item.visible ? item.width : 0))
            height: 60
        }
        Label { width: body.width; horizontalAlignment: Text.AlignHCenter; text: group.caption; color: OpenWordsTheme.muted; font.pixelSize: 11 }
    }
    component Divider: Rectangle { width: 1; height: 74; color: OpenWordsTheme.line }
    component Big: Tool { large: true; label: true }
    component StyleTile: Button {
        id: tile
        required property string styleName
        required property int sampleSize
        implicitWidth: 84; implicitHeight: 58
        focusPolicy: Qt.TabFocus
        Accessible.name: text
        onClicked: root.chooseStyle(styleName)
        background: Rectangle {
            radius: 5
            color: tile.hovered ? OpenWordsTheme.hover : "white"
            border.color: tile.visualFocus || (root.fmt.StyleApply === tile.styleName || (tile.styleName === "Standard" && root.fmt.StyleApply === "Default Paragraph Style")) ? OpenWordsTheme.blue : OpenWordsTheme.line
        }
        contentItem: Column {
            spacing: 2
            Text {
                width: parent.width; height: 31; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                text: "AaBb"; font.family: "Calibri"; font.pixelSize: tile.sampleSize
                font.weight: tile.sampleSize > 17 ? Font.DemiBold : Font.Normal
                color: tile.sampleSize > 17 ? "#235591" : OpenWordsTheme.ink
            }
            Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: tile.text; font.family: root.font.family; font.pixelSize: 11; color: OpenWordsTheme.muted }
        }
    }
    component EditItems: CommandMenu {
        CommandItem { action: undoAction; symbol: "arrow_undo"; keys: "Ctrl+Z" }
        CommandItem { action: redoAction; symbol: "arrow_redo"; keys: "Ctrl+Y" }
        MenuSeparator {}
        CommandItem { action: cutAction; symbol: "cut"; keys: "Ctrl+X" }
        CommandItem { action: copyAction; symbol: "copy"; keys: "Ctrl+C" }
        CommandItem { action: pasteAction; symbol: "clipboard"; keys: "Ctrl+V" }
        CommandItem { action: selectAllAction; keys: "Ctrl+A" }
        MenuSeparator {}
        CommandItem { action: findAction; symbol: "search"; keys: "Ctrl+F" }
        CommandItem { visible: office.inTable; text: qsTr("Table tools"); symbol: "table"; onTriggered: root.goTab("table") }
        CommandItem { visible: office.imageSelected; text: qsTr("Picture tools"); symbol: "image"; onTriggered: root.goTab("picture") }
    }
    EditItems { id: editMenu }
    CommandMenu {
        id: fileMenu
        parent: fileButton; y: fileButton.height + 4
        CommandItem { action: newAction; symbol: "document_add"; keys: "Ctrl+N" }
        CommandItem { action: newHtmlAction; symbol: "code"; keys: "Ctrl+Shift+N" }
        CommandItem { action: openAction; symbol: "folder_open"; keys: "Ctrl+O" }
        MenuSeparator {}
        CommandItem { action: saveAction; symbol: "save"; keys: "Ctrl+S" }
        CommandItem { action: saveAsAction; symbol: "document_text" }
        CommandItem { action: exportPdfAction; symbol: "document_pdf" }
        MenuSeparator {}
        CommandItem { action: quitAction; symbol: "arrow_exit"; keys: "Ctrl+Q" }
    }
    CommandMenu {
        id: paragraphMenu
        CommandItem { action: bulletsAction; symbol: "text_bullet_list_ltr" }
        CommandItem { action: numberingAction; symbol: "text_number_list_ltr" }
        CommandItem { text: qsTr("Decrease indent"); symbol: "text_indent_decrease_ltr"; onTriggered: root.apply("DecrementIndent") }
        CommandItem { text: qsTr("Increase indent"); symbol: "text_indent_increase_ltr"; onTriggered: root.apply("IncrementIndent") }
        MenuSeparator {}
        CommandItem { action: alignLeftAction; symbol: "text_align_left" }
        CommandItem { action: alignCenterAction; symbol: "text_align_center" }
        CommandItem { action: alignRightAction; symbol: "text_align_right" }
        CommandItem { action: justifyAction; symbol: "text_align_justify" }
    }
    CommandMenu {
        id: styles
        Repeater {
            model: ["Standard", "Title", "Subtitle", "Heading 1", "Heading 2", "Heading 3", "Text body"]
            CommandItem {
                required property string modelData
                text: modelData === "Standard" ? qsTr("Normal") : modelData
                onTriggered: root.chooseStyle(modelData)
            }
        }
    }
    Popup {
        id: colors
        property bool marker
        function openBelow(button) { parent = button; x = 0; y = button.height + 4; open() }
        padding: 13; margins: 8
        background: Rectangle { radius: 8; border.color: OpenWordsTheme.line }
        contentItem: Column {
            spacing: 10
            Label { text: colors.marker ? qsTr("Highlight color") : qsTr("Text color"); font.bold: true }
            Grid {
                columns: 6; spacing: 5
                Repeater {
                    model: ["#191f29","#566273","#a4adba","#ced5df","#edf0f5","#ffffff",
                            "#b32639","#df622d","#f2b600","#15845e","#2162ce","#8045bb",
                            "#ffadae","#ffd5a2","#fff078","#adf3bc","#b3dfff","#dfc4ff"]
                    Button {
                        id: swatch
                        required property string modelData
                        width: 26; height: 26; Accessible.name: modelData
                        background: Rectangle { color: swatch.modelData; radius: 4; border.color: swatch.hovered || swatch.visualFocus ? OpenWordsTheme.blue : OpenWordsTheme.line }
                        onClicked: {
                            colors.close()
                            if (root.wordMode) root.check(office.setColor(modelData, colors.marker))
                            else { editor.cursorSelection.color = modelData; root.focusDocument() }
                        }
                    }
                }
            }
            Tool {
                visible: root.wordMode
                text: colors.marker ? qsTr("Remove highlight") : qsTr("Automatic")
                onClicked: { colors.close(); root.check(office.setColor("transparent", colors.marker)) }
            }
        }
    }

    header: FocusScope {
        id: ribbon
        implicitHeight: 44 + (root.collapsed ? 0 : 96) + (root.searching ? 44 : 0)
        Keys.onEscapePressed: root.focusDocument()
        Rectangle { anchors.fill: parent; color: "#f3f6fb" }
        RowLayout {
            x: 12; width: parent.width - 24; height: 44; spacing: 3
            Tool {
                id: fileButton
                primary: true; text: qsTr("File"); symbol: "chevron_down"; iconSize: 14; label: true
                LayoutMirroring.enabled: true
                onClicked: fileMenu.open()
            }
            Tool { visible: !root.narrow; action: openAction; symbol: "folder_open"; hint: qsTr("Open (Ctrl+O)") }
            Tool { visible: root.width >= 540 || !pictureTab.visible; action: saveAction; symbol: "save"; tint: OpenWordsTheme.blue; hint: qsTr("Save (Ctrl+S)") }
            Tool { visible: !root.narrow; action: undoAction; symbol: "arrow_undo"; hint: qsTr("Undo (Ctrl+Z)") }
            Tool { visible: !root.narrow; action: redoAction; symbol: "arrow_redo"; hint: qsTr("Redo (Ctrl+Y)") }
            Rectangle { Layout.leftMargin: 6; Layout.rightMargin: 6; implicitWidth: 1; implicitHeight: 19; color: "#cbd3df" }
            Tab { id: homeTab; key: "home"; text: qsTr("Home") }
            Tab { id: insertTab; key: "insert"; text: qsTr("Insert"); visible: root.wordMode }
            Tab { id: viewTab; key: "view"; text: qsTr("View") }
            Tab { id: tableTab; key: "table"; text: qsTr("Table"); visible: root.wordMode && office.inTable; tint: "#007d78" }
            Tab { id: pictureTab; key: "picture"; text: qsTr("Picture"); visible: root.wordMode && office.imageSelected; tint: "#7947b5" }
            Item { Layout.fillWidth: true }
            Tool { action: findAction; symbol: "search"; selected: root.searching; hint: qsTr("Find (Ctrl+F)") }
            Tool { action: foldAction; symbol: root.collapsed ? "chevron_down" : "chevron_up"; iconSize: 16; hint: text + " (Ctrl+F1)" }
        }
        Rectangle {
            visible: !root.collapsed
            x: 8; y: 44; width: parent.width - 16; height: 95
            radius: 9; border.color: OpenWordsTheme.line
            Rectangle { z: -1; y: 2; width: parent.width; height: parent.height; radius: 9; color: "#100f2948" }
            StackLayout {
                id: panels
                x: root.narrow ? 7 : 15; y: 9; width: parent.width - 2*x; height: 80
                currentIndex: ["home","insert","view","table","picture"].indexOf(root.ribbonTab)
                Row {
                    spacing: root.narrow ? 6 : 13
                    Group {
                        caption: root.narrow ? qsTr("Editing") : qsTr("Clipboard")
                        Row {
                            Big { visible: !root.narrow; action: pasteAction; text: qsTr("Paste"); symbol: "clipboard"; tint: "#b77718" }
                            Column {
                                visible: !root.narrow
                                Tool { action: cutAction; symbol: "cut"; hint: qsTr("Cut (Ctrl+X)") }
                                Tool { action: copyAction; symbol: "copy"; hint: qsTr("Copy (Ctrl+C)") }
                            }
                            Big { visible: root.narrow; text: qsTr("Edit"); symbol: "clipboard"; onClicked: editMenu.popup(this,0,height) }
                        }
                    }
                    Divider {}
                    Group {
                        caption: qsTr("Font")
                        Column {
                            spacing: 3
                            Row {
                                spacing: 5
                                FormatBox {
                                    width: root.narrow ? 119 : 157
                                    id: familyBox
                                    model: Qt.fontFamilies()
                                    currentLabel: root.familyName
                                    Accessible.name: qsTr("Font family")
                                    onChosen: function(value) {
                                        if (root.wordMode) root.check(office.setFamily(value))
                                        else { editor.cursorSelection.font.family = value; root.focusDocument() }
                                    }
                                }
                                FormatBox {
                                    id: sizeBox
                                    width: 62; numeric: true
                                    model: ["8","9","10","11","12","14","16","18","20","22","24","26","28","32","36","48","60","72"]
                                    currentLabel: root.pointLabel
                                    validator: IntValidator { bottom: 1; top: 999 }
                                    Accessible.name: qsTr("Font size in points")
                                    onChosen: function(value) { if (+value >= 1 && +value <= 999) root.applyFontSize(+value) }
                                }
                            }
                            Row {
                                spacing: root.narrow ? 0 : 2
                                Tool { action: boldAction; symbol: "text_bold"; hint: qsTr("Bold (Ctrl+B)") }
                                Tool { action: italicAction; symbol: "text_italic"; hint: qsTr("Italic (Ctrl+I)") }
                                Tool { action: underlineAction; symbol: "text_underline"; hint: qsTr("Underline (Ctrl+U)") }
                                Tool { action: strikeAction; symbol: "text_strikethrough" }
                                Tool { symbol: "text_color"; hint: qsTr("Text color"); onClicked: root.chooseColor(this,false)
                                    Rectangle { anchors.horizontalCenter: parent.horizontalCenter; y: 22; width: 15; height: 3; color: root.inkFor("Color","#db3948") }
                                }
                                Tool { visible: root.wordMode; symbol: "highlight"; hint: qsTr("Highlight"); onClicked: root.chooseColor(this,true)
                                    Rectangle { anchors.horizontalCenter: parent.horizontalCenter; y: 22; width: 16; height: 3; color: root.inkFor("BackColor","#ffcb34") }
                                }
                                Tool { visible: root.wordMode && !root.narrow; symbol: "text_clear_formatting"; hint: qsTr("Clear direct formatting"); onClicked: root.apply("ResetAttributes") }
                            }
                        }
                    }
                    Divider {}
                    Group {
                        caption: root.narrow && root.wordMode ? "" : qsTr("Paragraph")
                        Big { visible: root.narrow && root.wordMode; text: qsTr("Paragraph"); symbol: "text_align_left"; onClicked: paragraphMenu.popup(this,0,height) }
                        Column {
                            visible: !root.narrow || !root.wordMode
                            spacing: 2
                            Row {
                                visible: root.wordMode; spacing: 4
                                Tool { action: bulletsAction; symbol: "text_bullet_list_ltr" }
                                Tool { action: numberingAction; symbol: "text_number_list_ltr" }
                                Tool { symbol: "text_indent_decrease_ltr"; hint: qsTr("Decrease indent"); onClicked: root.apply("DecrementIndent") }
                                Tool { symbol: "text_indent_increase_ltr"; hint: qsTr("Increase indent"); onClicked: root.apply("IncrementIndent") }
                            }
                            Row {
                                spacing: 4
                                Tool { action: alignLeftAction; symbol: "text_align_left" }
                                Tool { action: alignCenterAction; symbol: "text_align_center" }
                                Tool { action: alignRightAction; symbol: "text_align_right" }
                                Tool { action: justifyAction; symbol: "text_align_justify" }
                            }
                        }
                    }
                    Divider { visible: root.wordMode }
                    Group {
                        visible: root.wordMode; caption: qsTr("Styles")
                        Row {
                            spacing: 4
                            StyleTile { visible: root.width >= 860; text: qsTr("Normal"); styleName: "Standard"; sampleSize: 16 }
                            StyleTile { visible: root.width >= 950; text: qsTr("Heading 1"); styleName: "Heading 1"; sampleSize: 23 }
                            StyleTile { visible: root.width >= 1040; text: qsTr("Heading 2"); styleName: "Heading 2"; sampleSize: 19 }
                            StyleTile { visible: root.width >= 1130; text: qsTr("Title"); styleName: "Title"; sampleSize: 26 }
                            Tool {
                                height: 58; symbol: root.width >= 860 ? "chevron_down" : "text_edit_style"
                                hint: qsTr("Paragraph styles"); onClicked: styles.popup(this,0,height)
                            }
                        }
                    }
                    Divider { visible: root.width >= 760 }
                    Group {
                        visible: root.width >= 760; caption: qsTr("Editing")
                        Row {
                            Big { text: qsTr("Select all"); symbol: "document_text"; onClicked: selectAllAction.trigger() }
                            Big { text: qsTr("Edit"); symbol: "more_horizontal"; onClicked: editMenu.popup(this,0,height) }
                        }
                    }
                }
                Row {
                    spacing: 14
                    Group { caption: qsTr("Pages"); Big { action: pageBreakAction; text: qsTr("Page break"); symbol: "document_page_break" } }
                    Divider {}
                    Group { caption: qsTr("Tables"); Big { action: insertTableAction; text: qsTr("Table"); symbol: "table" } }
                    Divider {}
                    Group { caption: qsTr("Illustrations"); Big { action: insertPictureAction; text: qsTr("Picture"); symbol: "image"; tint: "#008079" } }
                }
                Row {
                    spacing: root.narrow ? 4 : 14
                    Group {
                        visible: root.wordMode; caption: qsTr("Zoom")
                        Row {
                            Big { action: zoomOutAction; text: qsTr("Out"); symbol: "zoom_out" }
                            Big { action: zoomInAction; text: qsTr("In"); symbol: "zoom_in" }
                            Big { action: actualSizeAction; text: "100%"; symbol: "document_one_page" }
                            Big { action: fitWidthAction; text: qsTr("Fit width"); symbol: "document_width" }
                            Big { text: qsTr("Full page"); symbol: "document_fit"; onClicked: office.fitPage() }
                        }
                    }
                    Divider { visible: root.wordMode }
                    Group {
                        caption: qsTr("Workspace")
                        Row {
                            Big { visible: root.wordMode; text: qsTr("Ruler"); symbol: "ruler"; selected: root.showRuler; onClicked: root.showRuler = !root.showRuler }
                            Big { action: foldAction; symbol: "panel_top_contract" }
                        }
                    }
                }
                Row {
                    spacing: 8
                    Group {
                        caption: qsTr("Insert")
                        Row {
                            Big { action: rowAfterAction; text: qsTr("Row below"); symbol: "table_insert_row" }
                            Big { action: columnAfterAction; text: qsTr("Column right"); symbol: "table_insert_column" }
                        }
                    }
                    Divider {}
                    Group {
                        caption: qsTr("Delete")
                        Row {
                            Big { action: deleteRowsAction; text: qsTr("Rows"); symbol: "table_delete_row"; tint: OpenWordsTheme.red }
                            Big { action: deleteColumnsAction; text: qsTr("Columns"); symbol: "table_delete_column"; tint: OpenWordsTheme.red }
                            Big { action: deleteTableAction; text: qsTr("Table"); symbol: "delete"; tint: OpenWordsTheme.red }
                        }
                    }
                }
                Row {
                    Group {
                        caption: qsTr("Picture size")
                        Row {
                            Big { action: shrinkPictureAction; text: qsTr("Smaller"); symbol: "resize_small" }
                            Big { action: growPictureAction; text: qsTr("Larger"); symbol: "resize_large" }
                            Big { action: scalePictureAction; text: qsTr("Scale…"); symbol: "resize" }
                        }
                    }
                }
            }
        }
        RowLayout {
            visible: root.searching
            anchors.right: parent.right; anchors.rightMargin: 12; anchors.bottom: parent.bottom
            height: 44; spacing: 3
            Label { text: root.searchNote; color: OpenWordsTheme.muted }
            TextField {
                id: query
                implicitWidth: root.narrow ? 175 : 275
                placeholderText: qsTr("Find in document")
                selectByMouse: true
                background: Rectangle { radius: 5; border.color: query.activeFocus ? OpenWordsTheme.blue : OpenWordsTheme.line }
                onTextChanged: root.searchNote = ""
                onAccepted: root.find(false)
                Keys.onEscapePressed: root.toggleFind()
            }
            Tool { symbol: "chevron_up"; hint: qsTr("Previous match"); onClicked: root.find(true) }
            Tool { symbol: "chevron_down"; hint: qsTr("Next match"); onClicked: root.find(false) }
            Tool { symbol: "dismiss"; hint: qsTr("Close search"); onClicked: root.toggleFind() }
        }
    }

    Item {
        id: viewport
        clip: true
        anchors.fill: parent

        ScrollView {
            id: scroller
            anchors.fill: parent
            visible: !root.wordMode
            // The editor's padding depends on the view width, so the view must not size itself from the editor.
            implicitWidth: 800
            implicitHeight: 600
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            TextArea {
                id: editor
                TapHandler { acceptedButtons: Qt.RightButton; onTapped: editMenu.popup() }

                // A centred sheet with page-like margins; the sheet runs the full height for continuous writing.
                readonly property real pageWidth: Math.min(816, scroller.availableWidth - 32)
                readonly property real pageMargin: Math.max(24, Math.min(80, pageWidth * 0.1))
                readonly property real sideInset: Math.max(0, (width - pageWidth) / 2)

                textFormat: TextEdit.RichText
                wrapMode: TextEdit.Wrap
                selectByMouse: true
                persistentSelection: true
                leftPadding: sideInset + pageMargin
                rightPadding: sideInset + pageMargin
                topPadding: 88
                bottomPadding: 56
                font.family: "Georgia"
                font.pointSize: 12
                color: "#1f1d1a"
                selectionColor: "#b6cdea"
                selectedTextColor: "#1f1d1a"
                placeholderText: qsTr("Start writing…")
                placeholderTextColor: "#8995a6"

                background: Rectangle {
                    color: root.color
                    Rectangle {
                        x: editor.sideInset
                        width: editor.pageWidth
                        y: 16
                        height: parent.height - 16
                        color: "#ffffff"
                        border.color: "#d3d9e2"
                    }
                }
            }
        }

        Item {
            id: ruler
            visible: root.wordMode && root.showRuler
            width: parent.width; height: visible ? 24 : 0; clip: true
            Rectangle {
                id: scaleStrip
                x: office.pageRect.x; width: office.pageRect.width; y: 4; height: 20
                color: "white"; border.color: OpenWordsTheme.line; radius: 2; clip: true
                readonly property real unit: 96 * office.zoom / 2.54
                Repeater {
                    model: ruler.visible ? Math.floor(parent.width / parent.unit * 5) : 0
                    Item {
                        required property int index
                        x: (index+1) * scaleStrip.unit / 5
                        readonly property bool major: (index+1) % 5 === 0
                        Rectangle { y: 15; width: 1; height: 4; color: "#909caf" }
                        Text {
                            visible: parent.major && (office.zoom >= 0.55 || (parent.index+1)%10 === 0)
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: (parent.index+1)/5; font.pixelSize: 10; color: OpenWordsTheme.muted
                        }
                    }
                }
            }
            Accessible.name: qsTr("Page ruler in centimeters")
        }

        // Paints Word pages and handles pointer, wheel, keyboard, clipboard and IME input itself.
        OfficeView {
            id: office
            TapHandler { acceptedButtons: Qt.RightButton; onTapped: editMenu.popup() }
            anchors.fill: parent
            anchors.topMargin: ruler.height
            visible: root.wordMode
            activeFocusOnTab: true
            Accessible.role: Accessible.Document
            Accessible.name: root.documentName
        }

        ScrollBar {
            id: pageScroll
            anchors.topMargin: ruler.height
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: sideScroll.visible ? sideScroll.height : 0
            orientation: Qt.Vertical
            visible: root.wordMode && size < 1
            policy: ScrollBar.AlwaysOn
            padding: 3
            background: null
            contentItem: Rectangle {
                implicitWidth: 7; implicitHeight: 7; radius: 4
                color: pageScroll.pressed ? OpenWordsTheme.blue : pageScroll.hovered ? "#8492a5" : "#b2bdcc"
                Behavior on color { ColorAnimation { duration: 90 } }
            }
            minimumSize: 0.04
            size: office.contentHeight > 0 ? Math.min(1, office.height / office.contentHeight) : 1
            position: office.contentHeight > 0 ? office.scrollY / office.contentHeight : 0
            onPositionChanged: if (pressed) office.scrollY = position * office.contentHeight
            ToolTip.visible: pressed
            ToolTip.text: qsTr("Page %1 of %2").arg(office.page).arg(office.pageCount)
        }

        ScrollBar {
            id: sideScroll
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: pageScroll.visible ? pageScroll.width : 0
            orientation: Qt.Horizontal
            visible: root.wordMode && size < 1
            policy: ScrollBar.AlwaysOn
            padding: 3
            background: null
            contentItem: Rectangle {
                implicitWidth: 7; implicitHeight: 7; radius: 4
                color: sideScroll.pressed ? OpenWordsTheme.blue : sideScroll.hovered ? "#8492a5" : "#b2bdcc"
                Behavior on color { ColorAnimation { duration: 90 } }
            }
            minimumSize: 0.04
            size: office.contentWidth > 0 ? Math.min(1, office.width / office.contentWidth) : 1
            position: office.contentWidth > 0 ? office.scrollX / office.contentWidth : 0
            onPositionChanged: if (pressed) office.scrollX = position * office.contentWidth
        }
    }

    footer: Rectangle {
        implicitHeight: 33
        color: "#fafbfd"
        Rectangle { width: parent.width; height: 1; color: OpenWordsTheme.line }
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 15; anchors.rightMargin: 10; spacing: 9
            Image { source: OpenWordsTheme.icon(root.wordMode ? "document_one_page" : "code"); sourceSize: Qt.size(17,17); opacity: 0.64 }
            Tool {
                visible: root.wordMode
                text: qsTr("Page %1 of %2").arg(Math.max(1,office.page)).arg(Math.max(1,office.pageCount))
                hint: qsTr("Go to page"); font.pixelSize: 12; leftPadding: 2
                onClicked: pageDialog.open()
            }
            Label { visible: !root.wordMode; text: qsTr("%1 characters").arg(editor.length); font.pixelSize: 12 }
            Rectangle { implicitWidth: 1; implicitHeight: 14; color: OpenWordsTheme.line }
            Label {
                text: root.flashText || (root.modified ? qsTr("Unsaved changes") : root.wordMode ? qsTr("Word document") : qsTr("HTML draft"))
                Layout.fillWidth: true; elide: Text.ElideRight; color: OpenWordsTheme.muted; font.pixelSize: 12
                ToolTip.visible: statusHover.hovered; ToolTip.text: text
                HoverHandler { id: statusHover }
            }
            RowLayout {
                visible: root.wordMode; spacing: 2
                Tool { action: fitWidthAction; symbol: "document_width"; hint: qsTr("Fit page width"); iconSize: 18 }
                Tool { action: zoomOutAction; symbol: "subtract"; iconSize: 16 }
                Slider {
                    id: zoomSlider
                    from: 0.25; to: 3; stepSize: 0.05; value: office.zoom
                    implicitWidth: root.narrow ? 76 : 136; implicitHeight: 28
                    focusPolicy: Qt.TabFocus; Accessible.name: qsTr("Zoom")
                    onMoved: root.setZoom(value)
                    background: Rectangle {
                        x: zoomSlider.leftPadding; y: (zoomSlider.height-height)/2
                        width: zoomSlider.availableWidth; height: 3; radius: 2; color: "#d1d8e3"
                        Rectangle { width: parent.width*zoomSlider.visualPosition; height: 3; radius: 2; color: OpenWordsTheme.blue }
                    }
                    handle: Rectangle {
                        x: zoomSlider.leftPadding+zoomSlider.visualPosition*(zoomSlider.availableWidth-width)
                        y: (zoomSlider.height-height)/2; width: 13; height: 13; radius: 7
                        color: zoomSlider.pressed ? OpenWordsTheme.pale : "white"; border.width: zoomSlider.visualFocus ? 3 : 2; border.color: OpenWordsTheme.blue
                    }
                }
                Tool { action: zoomInAction; symbol: "add"; iconSize: 16 }
                Tool {
                    text: Math.round(office.zoom*100)+"%"; implicitWidth: 55
                    hint: qsTr("Zoom presets"); onClicked: zoomMenu.popup(this,0,-zoomMenu.implicitHeight)
                }
            }
        }
    }

    CommandMenu {
        id: zoomMenu
        implicitWidth: 152
        onClosed: root.focusDocument()
        Repeater {
            model: [50,75,100,125,150,200]
            CommandItem {
                required property int modelData
                text: modelData+"%"
                symbol: Math.round(office.zoom*100) === modelData ? "check" : ""
                onTriggered: root.setZoom(modelData/100)
            }
        }
        MenuSeparator {}
        CommandItem { action: fitWidthAction; symbol: "document_width" }
    }

    FileDialog {
        id: openDialog
        title: qsTr("Open Document")
        fileMode: FileDialog.OpenFile
        nameFilters: office.available ? [qsTr("Documents (*.docx *.html)"), qsTr("Word documents (*.docx)"),
                                         qsTr("HTML documents (*.html)")]
                                      : [qsTr("HTML documents (*.html)")]
        onAccepted: root.load(selectedFile)
        onRejected: root.focusDocument()
    }

    FileDialog {
        id: saveDialog
        title: root.wordMode ? qsTr("Save Word Document As") : qsTr("Save Document As")
        fileMode: FileDialog.SaveFile
        defaultSuffix: root.wordMode ? "docx" : "html"
        nameFilters: root.wordMode ? [qsTr("Word documents (*.docx)")] : [qsTr("HTML documents (*.html)")]
        onAccepted: {
            const next = root.afterSave
            root.afterSave = null
            if (root.writeTo(selectedFile)) {
                if (next)
                    next()
                else
                    root.focusDocument()
            }
        }
        onRejected: {
            root.afterSave = null
            root.focusDocument()
        }
    }

    FileDialog {
        id: pdfDialog
        title: qsTr("Export as PDF")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "pdf"
        nameFilters: [qsTr("PDF documents (*.pdf)")]
        onAccepted: root.writePdf(selectedFile)
        onRejected: root.focusDocument()
    }

    FileDialog {
        id: imageDialog
        title: qsTr("Insert Picture")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.gif *.bmp *.svg *.webp)")]
        onAccepted: root.insertImage(selectedFile)
        onRejected: root.focusDocument()
    }

    component NumberBox: SpinBox {
        id: number
        editable: true
        function commit() {
            const input = contentItem as TextInput
            if (!input)
                return
            const raw = input.text.trim()
            if (raw.length > 0) {
                try {
                    const parsed = Number.fromLocaleString(locale, raw)
                    if (Number.isFinite(parsed))
                        value = Math.max(from, Math.min(to, Math.round(parsed)))
                } catch (e) {}
            }
            input.text = Number(value).toLocaleString(locale, "f", 0)
        }
        implicitWidth: 150; implicitHeight: 36
        background: Rectangle { radius: 6; border.color: number.activeFocus ? OpenWordsTheme.blue : OpenWordsTheme.line }
        up.indicator: Image {
            x: number.width-32; y: 2; width: 30; height: 32; sourceSize: Qt.size(16,16)
            fillMode: Image.Pad; source: OpenWordsTheme.icon("add"); opacity: number.up.hovered ? 1 : 0.65
        }
        down.indicator: Image {
            x: 2; y: 2; width: 30; height: 32; sourceSize: Qt.size(16,16)
            fillMode: Image.Pad; source: OpenWordsTheme.icon("subtract"); opacity: number.down.hovered ? 1 : 0.65
        }
    }
    Sheet {
        id: pageDialog
        title: qsTr("Go to page"); confirmText: qsTr("Go")
        onOpened: { pageBox.value = office.page; pageBox.contentItem.forceActiveFocus(); (pageBox.contentItem as TextInput).selectAll() }
        onAccepted: { pageBox.commit(); office.goToPage(pageBox.value); root.focusDocument() }
        onRejected: root.focusDocument()
        contentItem: RowLayout {
            Label { text: qsTr("Page (1–%1)").arg(office.pageCount); Layout.fillWidth: true }
            NumberBox { id: pageBox; from: 1; to: Math.max(1,office.pageCount); Accessible.name: qsTr("Page number"); Keys.onReturnPressed: pageDialog.accept(); Keys.onEnterPressed: pageDialog.accept() }
        }
    }
    Sheet {
        id: tableDialog
        title: qsTr("Insert table"); confirmText: qsTr("Insert")
        onOpened: { rowsBox.contentItem.forceActiveFocus(); (rowsBox.contentItem as TextInput).selectAll() }
        onAccepted: { rowsBox.commit(); columnsBox.commit(); root.insertTable(rowsBox.value, columnsBox.value) }
        onRejected: root.focusDocument()
        contentItem: GridLayout {
            columns: 2; rowSpacing: 14
            Label { text: qsTr("Rows"); Layout.fillWidth: true }
            NumberBox { id: rowsBox; from: 1; to: 50; value: 3; Accessible.name: qsTr("Rows"); Keys.onReturnPressed: tableDialog.accept(); Keys.onEnterPressed: tableDialog.accept() }
            Label { text: qsTr("Columns") }
            NumberBox { id: columnsBox; from: 1; to: 50; value: 3; Accessible.name: qsTr("Columns"); Keys.onReturnPressed: tableDialog.accept(); Keys.onEnterPressed: tableDialog.accept() }
        }
    }
    Sheet {
        id: scaleDialog
        title: qsTr("Resize picture"); confirmText: qsTr("Resize")
        onOpened: { scaleBox.value = 100; scaleBox.contentItem.forceActiveFocus(); (scaleBox.contentItem as TextInput).selectAll() }
        onAccepted: { scaleBox.commit(); if (scaleBox.value === 100) root.focusDocument(); else root.resizeImage(scaleBox.value/100) }
        onRejected: root.focusDocument()
        contentItem: RowLayout {
            Label { text: qsTr("Scale (%)"); Layout.fillWidth: true }
            NumberBox { id: scaleBox; from: 10; to: 500; stepSize: 10; value: 100; Accessible.name: qsTr("Scale percentage"); Keys.onReturnPressed: scaleDialog.accept(); Keys.onEnterPressed: scaleDialog.accept() }
        }
    }
    Sheet {
        id: unsavedDialog
        contentHeight: Math.max(22, contentItem.implicitHeight)
        title: qsTr("Save changes to %1?").arg(root.documentName)
        confirmText: qsTr("Save"); discardable: true
        contentItem: Label { text: qsTr("If you don’t save, your changes will be lost."); wrapMode: Text.Wrap; color: OpenWordsTheme.muted }
        onAccepted: { const next = root.pendingAction; root.pendingAction = null; root.save(next) }
        onDiscardRequested: {
            // Closing a dialog can emit rejected and clear the pending action.
            const next = root.pendingAction
            root.pendingAction = null
            close()
            if (next) next()
        }
        onRejected: { root.pendingAction = null; root.focusDocument() }
    }
    Sheet {
        id: errorDialog
        property string text
        property string informativeText
        title: text; cancellable: false
        contentItem: Label { text: errorDialog.informativeText; color: OpenWordsTheme.muted; wrapMode: Text.Wrap; textFormat: Text.PlainText }
        onClosed: root.focusDocument()
    }
}
