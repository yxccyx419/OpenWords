import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

MenuItem {
    id: entry
    property string symbol
    property string keys
    implicitHeight: visible ? 34 : 0
    height: visible ? 34 : 0
    opacity: enabled ? 1 : 0.4
    indicator: null
    contentItem: RowLayout {
        spacing: 9
        Image {
            source: OpenWordsTheme.icon(entry.symbol)
            sourceSize: Qt.size(20,20)
            Layout.preferredWidth: 20
            Layout.preferredHeight: 20
            opacity: 0.78
        }
        Label { text: entry.text.replace(/&/g, ""); color: OpenWordsTheme.ink; Layout.fillWidth: true; elide: Text.ElideRight }
        Label { text: entry.keys; color: OpenWordsTheme.muted; font.pixelSize: 12 }
    }
    background: Rectangle { radius: 5; color: entry.highlighted ? OpenWordsTheme.pale : "transparent" }
}
