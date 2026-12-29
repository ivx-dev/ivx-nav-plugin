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
    // Not onAcc: beside `acc`, QML read `onAcc: …` as acc's handler, not as a colour, and it stayed black by day. inkOnAlert alike.
    readonly property color inkOnAcc: dark ? "#000000" : "#ffffff"
    // The route's line and the vehicle: Godwit's green by night; by day the day's accent, as the green on a light map is too pale
    // for a line (2.9 to 1 over its ground, 4.7 so).
    readonly property color way: dark ? "#52A441" : "#3D7B31"
    readonly property color accSoft: dark ? Qt.rgba(82 / 255, 164 / 255, 65 / 255, 0.24) : "#DCEDD9"
    readonly property color heat: dark ? "#FF5453" : "#C62828"
    readonly property color inkOnAlert: dark ? "#000000" : "#ffffff"
    readonly property bool shadows: !dark
    // The car's typeface (IVX-HMI 8.1), which the shell's package brings: every digit in it is as wide as the next. Its bold is not
    // used, 600 is the heaviest. Where it is not installed, Inter, of our own files.
    readonly property bool packaged: Qt.fontFamilies().includes("Roboto Flex")
    readonly property string font: packaged ? "Roboto Flex" : regular.name
    property FontLoader regular: FontLoader { source: Theme.packaged ? "" : "assets/fonts/Inter-Regular.ttf" }
    property FontLoader semibold: FontLoader { source: Theme.packaged ? "" : "assets/fonts/Inter-SemiBold.ttf" }
}
