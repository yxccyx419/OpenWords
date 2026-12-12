pragma Singleton
import QtQuick

QtObject {
    readonly property color ink: "#202938"
    readonly property color muted: "#596779"
    readonly property color blue: "#205fce"
    readonly property color pale: "#e5efff"
    readonly property color hover: "#eef2f8"
    readonly property color line: "#dce1e9"
    readonly property color desk: "#e9edf3"
    readonly property color red: "#ba3544"
    function icon(name) { return name ? Qt.resolvedUrl("icons/" + name + ".svg") : "" }
}
