import QtQuick
import "Guide.js" as Guide

// The manoeuvre card of Godwit's NavApp.qml: the next turn, and what comes then.
Tile {
    id: card
    required property var state
    property bool short: false          // no room for "Then"
    readonly property var cur: state.next || null
    readonly property var next: state.then || null
    readonly property bool lost: state.fix !== "valid"
    visible: state.phase === "guiding"
    height: top.height + (thenRow.visible ? thenRow.height : 0)
    large: true
    radius: 22

    Item {
        id: top
        width: parent.width
        height: 104
        Rectangle {
            x: 16; y: 16
            width: 72; height: 72; radius: 18
            color: card.lost ? Theme.track : Guide.urgent(Guide.urgency(card.cur))
            Behavior on color { ColorAnimation { duration: 400 } }
            Icon { anchors.centerIn: parent; name: Guide.icon(card.cur); color: card.lost ? Theme.tx2 : "#000000"; size: 44 }
        }
        Column {
            x: 104
            width: parent.width - 120
            anchors.verticalCenter: parent.verticalCenter
            // Guidance stands still without a position, and says so
            Num { objectName: "distance"; width: parent.width; text: card.lost ? "No position" : card.cur ? Guide.distance(card.cur.in_m) : ""
                  font.pixelSize: card.lost ? 30 : 42; font.weight: Font.Bold; font.letterSpacing: -0.8 }
            Label { objectName: "road"; width: parent.width; text: card.cur ? card.cur.road : ""; color: Theme.tx2; font.pixelSize: 20; font.weight: Font.DemiBold; elide: Text.ElideRight }
        }
    }
    Rectangle {
        id: thenRow
        objectName: "then"
        visible: !!card.next && !card.short
        anchors.top: top.bottom
        width: parent.width
        height: 46
        color: Theme.track
        bottomLeftRadius: card.radius; bottomRightRadius: card.radius
        Row {
            x: 18
            anchors.verticalCenter: parent.verticalCenter
            spacing: 10
            Label { id: then; text: "Then"; color: Theme.tx2; font.pixelSize: 17; anchors.verticalCenter: parent.verticalCenter }
            Icon { name: Guide.icon(card.next); color: Theme.tx; size: 20; anchors.verticalCenter: parent.verticalCenter }
            Label { text: card.next ? card.next.road : ""; width: Math.min(implicitWidth, thenRow.width - then.width - 76); elide: Text.ElideRight
                    font.pixelSize: 17; font.weight: Font.DemiBold; anchors.verticalCenter: parent.verticalCenter }
        }
    }
}
