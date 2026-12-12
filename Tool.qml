import QtQuick
import QtQuick.Controls.Basic

Button {
    id: b
    property string symbol
    property string hint: text.replace(/&/g, "")
    property bool large: false
    property bool selected: action ? action.checked : false
    property bool primary: false
    property color tint: large ? OpenWordsTheme.blue : OpenWordsTheme.ink
    property int iconSize: large ? 29 : 20
    property bool label: large || !symbol
    display: !label ? AbstractButton.IconOnly : large ? AbstractButton.TextUnderIcon : AbstractButton.TextBesideIcon
    icon.source: OpenWordsTheme.icon(symbol)
    icon.width: iconSize
    icon.height: iconSize
    icon.color: primary ? "white" : selected ? OpenWordsTheme.blue : tint
    palette.buttonText: primary ? "white" : selected ? OpenWordsTheme.blue : tint === OpenWordsTheme.red ? tint : OpenWordsTheme.ink
    font.pixelSize: 13
    padding: 4
    leftPadding: label ? 9 : 4
    rightPadding: leftPadding
    spacing: 4
    implicitWidth: Math.max(30, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: large ? 60 : 29
    focusPolicy: Qt.TabFocus
    opacity: enabled ? 1 : 0.38
    Accessible.name: hint
    ToolTip.text: hint
    ToolTip.visible: hovered && hint.length > 0 && !down
    ToolTip.delay: 550
    background: Rectangle {
        radius: 5
        color: b.primary ? b.down ? "#174397" : b.hovered ? "#174fae" : OpenWordsTheme.blue
             : b.down ? "#d6e4fb" : b.selected ? OpenWordsTheme.pale : b.hovered ? OpenWordsTheme.hover : "transparent"
        border.width: b.visualFocus ? 2 : 0
        border.color: OpenWordsTheme.blue
        Behavior on color { ColorAnimation { duration: 85 } }
    }
}
