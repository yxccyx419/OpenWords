import QtQuick
import QtQuick.Controls.Basic

Menu {
    padding: 5
    margins: 6
    implicitWidth: 244
    popupType: Popup.Item
    background: Rectangle {
        radius: 9
        border.color: "#c9d1de"
        Rectangle { z: -1; anchors.fill: parent; anchors.margins: -3; y: 2; radius: 12; color: "#12203759" }
    }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 85 } }
}
