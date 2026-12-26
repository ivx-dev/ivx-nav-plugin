import QtQuick
import Navigation.Items
import "Guide.js" as Guide

// The manoeuvre card of Godwit's NavApp.qml: the next turn, and what comes then.
Tile {
    id: card
    required property var state
    property bool big: false            // turn by turn: the same card, larger
    property real tall: 0               // ... and this high, "Then" with it
    readonly property var cur: state.next || null
    readonly property var next: state.then || null
    readonly property bool lost: state.fix !== "valid"
    visible: state.phase === "guiding"
    height: big ? tall : top.height + (thenRow.visible ? thenRow.height : 0)
    large: true
    radius: 22

    Item {
        id: top
        width: parent.width
        height: card.big ? card.tall - (thenRow.visible ? thenRow.height : 0) : 104
        readonly property real sign: card.big ? Math.min(112, height - 32) : 72
        Rectangle {
            x: card.big ? 20 : 16; anchors.verticalCenter: parent.verticalCenter
            width: top.sign; height: top.sign; radius: top.sign / 4
            color: card.lost ? Theme.track : Guide.urgent(Guide.urgency(card.cur))
            Behavior on color { ColorAnimation { duration: 400 } }
            Icon { anchors.centerIn: parent; name: Guide.icon(card.cur); color: card.lost ? Theme.tx2 : "#000000"; size: Math.round(top.sign * 44 / 72) }
        }
        Column {
            x: top.sign + (card.big ? 40 : 32)
            width: parent.width - x - 16
            anchors.verticalCenter: parent.verticalCenter
            // Guidance stands still without a position, and says so
            Num { objectName: "distance"; width: parent.width; text: card.lost ? "No position" : card.cur ? Guide.distance(card.cur.in_m) : ""
                  font.pixelSize: card.lost ? (card.big ? 38 : 30) : card.big ? 60 : 42; font.weight: Font.DemiBold; font.letterSpacing: card.big ? -1.2 : -0.8 }
            Label { objectName: "road"; width: parent.width; text: card.cur ? card.cur.road : ""; color: Theme.tx2; font.pixelSize: card.big ? 24 : 20; font.weight: Font.DemiBold
                    wrapMode: card.big ? Text.Wrap : Text.NoWrap; maximumLineCount: card.big ? 2 : 1; elide: Text.ElideRight }
        }
    }
    Rectangle {
        id: thenRow
        objectName: "then"
        visible: !!card.next
        anchors.top: top.bottom
        width: parent.width
        height: card.big ? 52 : 46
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
