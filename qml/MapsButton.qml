import QtQuick

// Where there is no map: the way to the maps of this car.
Rectangle {
    id: button
    signal tapped
    objectName: "openMaps"
    width: words.implicitWidth + 56; height: 56; radius: 28
    color: tap.pressed ? Theme.accSoft : Theme.acc
    Label { id: words; anchors.centerIn: parent; text: "Load a map"; color: tap.pressed ? Theme.tx : Theme.inkOnAcc; font.pixelSize: 19; font.weight: Font.DemiBold }
    TapHandler { id: tap; onTapped: button.tapped() }
}
