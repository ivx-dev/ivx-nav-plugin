import QtQuick

// The search of Godwit's NavApp.qml, closed; `small`: a round button, where there is no room for its words.
Tile {
    id: pill
    property bool guiding: false
    property bool small: false
    signal tapped
    objectName: "search"
    height: 56
    radius: 28
    large: true
    Icon { x: pill.small ? 17 : 20; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 22; color: Theme.tx2 }
    Label { visible: !pill.small; x: 54; anchors.verticalCenter: parent.verticalCenter; text: pill.guiding ? "Change destination" : "Where to?"; color: Theme.tx2; font.pixelSize: 18 }
    TapHandler { onTapped: pill.tapped() }
}
