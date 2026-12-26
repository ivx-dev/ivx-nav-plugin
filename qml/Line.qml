import QtQuick
import Navigation.Items
import "Guide.js" as Guide

// On Home: the next turn in a line, no map; the parts of the manoeuvre card, smaller. Any width from 215 on. Godwit has
// no such card.
Item {
    id: card
    required property var state
    readonly property bool guiding: state.phase === "guiding"
    readonly property bool lost: state.fix !== "valid"
    implicitHeight: 56
    Rectangle {
        id: sign
        anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter }
        width: 40; height: 40; radius: 10
        color: card.guiding && !card.lost ? Guide.urgent(Guide.urgency(card.state.next)) : Theme.track
        Icon { anchors.centerIn: parent; size: 24; name: card.guiding ? Guide.icon(card.state.next) : "navigate"; color: card.guiding && !card.lost ? "#000000" : Theme.tx2 }
    }
    Num {
        id: far
        objectName: "distance"
        anchors { left: sign.right; leftMargin: 10; verticalCenter: parent.verticalCenter }
        text: !card.guiding ? "" : card.lost ? "No position" : card.state.next ? Guide.distance(card.state.next.in_m) : ""
        font { pixelSize: card.lost ? 17 : 24; weight: Font.DemiBold }
    }
    Label {
        objectName: "road"
        anchors { left: far.right; leftMargin: far.text ? 10 : 0; right: left.left; rightMargin: 10; verticalCenter: parent.verticalCenter }
        elide: Text.ElideRight
        text: card.guiding ? (card.state.next ? card.state.next.road : "") : card.state.phase === "arrived" ? "You have arrived: " + card.state.destination : card.state.maps === false ? "No maps installed" : card.state.problem ? Guide.problem(card.state.problem) : "No destination"
        color: Theme.tx2; font { pixelSize: 17; weight: Font.DemiBold }
    }
    Num {
        id: left
        anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
        text: card.guiding && !card.lost && card.width >= 330 ? Guide.minutes(card.state.remaining_s) : ""
        color: Theme.tx2; font.pixelSize: 17
    }
}
