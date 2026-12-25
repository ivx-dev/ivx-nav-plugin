import QtQuick
import Navigation.Items

// The search of Godwit's NavApp.qml, closed.
Tile {
    id: pill
    property bool guiding: false
    signal tapped
    objectName: "search"
    height: 56
    radius: 28
    large: true
    Icon { x: 20; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 22; color: Theme.tx2 }
    Label { x: 54; anchors.verticalCenter: parent.verticalCenter; text: pill.guiding ? "Change destination" : "Where to?"; color: Theme.tx2; font.pixelSize: 18 }
    TapHandler { onTapped: pill.tapped() }
}
