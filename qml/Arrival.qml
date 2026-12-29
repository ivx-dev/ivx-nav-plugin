import QtQuick
import Navigation.Items
import "Guide.js" as Guide

// The card of Godwit's NavApp.qml with the time of arrival, the destination and End.
Tile {
    id: card
    required property var state
    property real most: 1000            // no wider
    property date now: new Date()
    signal ended
    readonly property bool there: state.phase === "arrived"
    visible: state.phase === "guiding" || there
    width: Math.min(most, etaCol.implicitWidth + 40 + 56)
    height: 72
    radius: 24
    large: true
    Timer { interval: 10000; running: card.visible; repeat: true; triggeredOnStart: true; onTriggered: card.now = new Date() }
    Column {
        id: etaCol
        x: 20
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Row {
            spacing: 12
            Num { id: etaTime; objectName: "eta"; text: card.there ? "You have arrived" : Guide.clock(new Date(card.now.getTime() + (card.state.remaining_s || 0) * 1000)); font.pixelSize: 26; font.weight: Font.DemiBold }
            Num { anchors.baseline: etaTime.baseline; objectName: "left"; text: card.there ? "" : Guide.minutes(card.state.remaining_s) + " · " + Guide.distance(card.state.remaining_m); color: Theme.tx2; font.pixelSize: 17 }
        }
        Label { objectName: "destination"; width: Math.min(implicitWidth, card.most - 96); elide: Text.ElideRight
                text: card.state.destination ? "to " + card.state.destination : ""; color: Theme.tx2; font.pixelSize: 15; font.weight: Font.DemiBold }
    }
    Rectangle {
        objectName: "end"
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        width: 48; height: 48; radius: 24
        color: Theme.heat
        Icon { anchors.centerIn: parent; name: "close"; color: Theme.inkOnAlert; size: 24 }
        TapHandler { onTapped: card.ended() }
    }
}
