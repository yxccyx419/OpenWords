pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic

ComboBox {
    id: box
    property string currentLabel
    property bool numeric: false
    signal chosen(string value)
    implicitHeight: 28
    editable: true
    function syncIndex() { currentIndex = find(currentLabel) }
    Component.onCompleted: syncIndex()
    onCurrentLabelChanged: syncIndex()
    onModelChanged: syncIndex()
    displayText: currentLabel
    onActivated: chosen(textAt(currentIndex))
    onAccepted: if (editText.trim()) chosen(editText.trim())
    leftPadding: 8
    rightPadding: 24
    background: Rectangle {
        color: "white"; radius: 4
        border.color: box.activeFocus ? OpenWordsTheme.blue : box.hovered ? "#9caec6" : OpenWordsTheme.line
    }
    indicator: Image {
        x: box.width - 21; y: 7; source: OpenWordsTheme.icon("chevron_down")
        sourceSize: Qt.size(14,14)
    }
    contentItem: TextField {
        font: box.font
        padding: 0
        background: null
        placeholderText: box.numeric ? qsTr("Size") : qsTr("Font")
        placeholderTextColor: OpenWordsTheme.muted
        text: activeFocus ? box.editText : box.currentLabel
        color: OpenWordsTheme.ink
        clip: true
        verticalAlignment: Text.AlignVCenter
        selectByMouse: true
        autoScroll: activeFocus
        onActiveFocusChanged: if (activeFocus) selectAll()
        validator: box.validator
    }
    delegate: ItemDelegate {
        id: option
        required property int index
        width: ListView.view.width
        height: 32
        highlighted: box.highlightedIndex === index
        contentItem: Text {
            text: box.textAt(option.index)
            font.family: box.numeric || /dings|symbol|icons|assets/i.test(text) ? box.font.family : text
            font.pixelSize: 14; color: OpenWordsTheme.ink
            elide: Text.ElideRight; verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle { radius: 4; color: option.highlighted || option.hovered ? OpenWordsTheme.pale : "white" }
    }
    popup: Popup {
        y: box.height + 3
        width: box.numeric ? 94 : 235
        height: Math.min(320, box.Window.height - 145, list.contentHeight + 10)
        margins: 6; padding: 5
        onAboutToShow: box.syncIndex()
        background: Rectangle { radius: 7; border.color: OpenWordsTheme.line }
        contentItem: ListView {
            id: list
            clip: true
            model: box.delegateModel
            currentIndex: box.highlightedIndex
            ScrollBar.vertical: ScrollBar {}
        }
    }
}
