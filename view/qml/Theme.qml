pragma Singleton
import QtQuick

// Godwit's hmi/qml/Theme.qml: the colours the navigation uses, light and dark, unchanged.
QtObject {
    property bool dark: true
    readonly property color bg: dark ? "#000000" : "#f5f5f5"
    readonly property color card: dark ? "#1a1a1a" : "#ffffff"
    readonly property color track: dark ? "#2a2a2a" : "#ebebeb"
    readonly property color tx: dark ? "#ffffff" : "#1a1a1a"
    readonly property color tx2: dark ? "#aaaaaa" : "#4a4a4a"
    readonly property color acc: dark ? "#7BC96A" : "#3D7B31"
    readonly property color onAcc: dark ? "#000000" : "#ffffff"
    readonly property color accSoft: dark ? Qt.rgba(82 / 255, 164 / 255, 65 / 255, 0.24) : "#DCEDD9"
    readonly property color heat: dark ? "#FF5453" : "#C62828"
    readonly property color onAlert: dark ? "#000000" : "#ffffff"
    readonly property bool shadows: !dark
    readonly property string font: regular.name
    property FontLoader regular: FontLoader { source: "../assets/fonts/Inter-Regular.ttf" }
    property FontLoader semibold: FontLoader { source: "../assets/fonts/Inter-SemiBold.ttf" }
    property FontLoader bold: FontLoader { source: "../assets/fonts/Inter-Bold.ttf" }
}
