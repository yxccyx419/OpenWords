import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Dialog {
    id: sheet
    property string confirmText: qsTr("OK")
    property bool cancellable: true
    property bool discardable: false
    signal discardRequested()
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(390, parent.width - 40)
    padding: 22
    closePolicy: Popup.CloseOnEscape
    Overlay.modal: Rectangle { color: "#52202b40" }
    background: Rectangle { radius: 12; border.color: OpenWordsTheme.line }
    header: Label {
        text: sheet.title; textFormat: Text.PlainText
        font.pixelSize: 19; font.weight: Font.DemiBold
        color: OpenWordsTheme.ink; wrapMode: Text.Wrap
        leftPadding: 22; rightPadding: 22; topPadding: 21
    }
    footer: RowLayout {
        spacing: 8
        Item { implicitWidth: 13 }
        Tool {
            objectName: "discardChanges"
            visible: sheet.discardable
            text: qsTr("Don't save"); tint: OpenWordsTheme.red
            onClicked: sheet.discardRequested()
        }
        Item { Layout.fillWidth: true }
        Tool { visible: sheet.cancellable; text: qsTr("Cancel"); onClicked: sheet.reject() }
        Tool {
            primary: true; text: sheet.confirmText
            implicitWidth: Math.max(82, implicitContentWidth + 26)
            implicitHeight: 34
            onClicked: sheet.accept()
        }
        Item { implicitWidth: 13; implicitHeight: 62; Layout.bottomMargin: 7 }
    }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 100 } }
}
