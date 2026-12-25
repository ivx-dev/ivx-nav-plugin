pragma Singleton
import QtQuick

// Every colour of the view, from Nina's autumn (the climate plugin's `Autumn` has the same).
QtObject {
    readonly property color ground: "#14100e"
    readonly property color accent: "#d97757"
    readonly property color amber: "#ffd9a8"
    readonly property color text: "#e9ddd3"
    readonly property color second: "#c9b8aa"
    readonly property color dim: "#8c7d71"
    readonly property color line: Qt.rgba(233 / 255, 221 / 255, 211 / 255, 0.18)
    readonly property color sheet: Qt.rgba(20 / 255, 16 / 255, 14 / 255, 0.88)     // what lies on the map
    readonly property color lit: "#fff4e8"
}
