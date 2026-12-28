import QtQuick
import Navigation.Items
import "Guide.js" as Guide

// On Home: the next turn in a line, no map; the parts of the manoeuvre card, smaller. Any width from 215 on. Godwit has
// no such card.
Item {
    id: card
    required property var state
    property var scheme: null       // the System UI's colours on Home (Card.qml), or none: the navigation's own (Theme.qml)
    readonly property color ground: scheme ? scheme.surface : Theme.track
    readonly property color words: scheme ? scheme.text : Theme.tx
    readonly property color second: scheme ? scheme.muted : Theme.tx2
    readonly property bool guiding: state.phase === "guiding"
    readonly property bool lost: state.fix !== "valid"
    implicitHeight: 56
    Rectangle {
        id: sign
        anchors { left: parent.left; leftMargin: 10; verticalCenter: parent.verticalCenter }
        width: 40; height: 40; radius: 10
        color: card.guiding && !card.lost ? Guide.urgent(Guide.urgency(card.state.next)) : card.ground
        Icon { anchors.centerIn: parent; size: 24; name: card.guiding ? Guide.icon(card.state.next) : "navigate"; color: card.guiding && !card.lost ? "#000000" : card.second }
    }
    Num {
        id: far
        objectName: "distance"
        anchors { left: sign.right; leftMargin: 10; verticalCenter: parent.verticalCenter }
        text: !card.guiding ? "" : card.lost ? "No position" : card.state.next ? Guide.distance(card.state.next.in_m) : ""
        color: card.words
        font { pixelSize: card.lost ? 17 : 24; weight: Font.DemiBold }
    }
    Label {
        objectName: "road"
        anchors { left: far.right; leftMargin: far.text ? 10 : 0; right: left.left; rightMargin: 10; verticalCenter: parent.verticalCenter }
        elide: Text.ElideRight
        text: card.guiding ? (card.state.next ? card.state.next.road : "") : card.state.phase === "arrived" ? "You have arrived: " + card.state.destination : card.state.maps === false ? "No maps installed" : card.state.problem ? Guide.problem(card.state.problem) : "No destination"
        color: card.second; font { pixelSize: 17; weight: Font.DemiBold }
    }
    Num {
        id: left
        anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
        text: card.guiding && !card.lost && card.width >= 330 ? Guide.minutes(card.state.remaining_s) : ""
        color: card.second; font.pixelSize: 17
    }
}
