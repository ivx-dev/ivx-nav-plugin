import QtQuick
import "Words.js" as Words

// On Home: the next turn in a line, no map. Any width from 215 on.
Item {
    id: card
    required property var state
    readonly property bool guiding: state.phase === "guiding"
    readonly property bool lost: state.fix !== "valid"
    implicitHeight: 56
    TurnSign {
        id: sign
        anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
        width: 34; height: 34
        turn: card.guiding && card.state.next ? card.state.next.turn : "arrive"
        color: card.guiding && !card.lost ? Autumn.accent : Autumn.dim
    }
    Text {
        id: far
        objectName: "distance"
        anchors { left: sign.right; leftMargin: 10; verticalCenter: parent.verticalCenter }
        text: !card.guiding ? "" : card.lost ? "No position" : card.state.next ? Words.distance(card.state.next.in_m) : ""
        color: Autumn.lit; font { pixelSize: card.lost ? 17 : 24; weight: Font.DemiBold }
    }
    Text {
        objectName: "road"
        anchors { left: far.right; leftMargin: far.text ? 10 : 0; right: left.left; rightMargin: 10; verticalCenter: parent.verticalCenter }
        elide: Text.ElideRight
        text: card.guiding ? (card.state.next ? card.state.next.road : "") : card.state.phase === "arrived" ? "You are there: " + card.state.destination : "No destination"
        textFormat: Text.PlainText
        color: Autumn.second; font.pixelSize: 17
    }
    Text {
        id: left
        anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
        text: card.guiding && !card.lost && card.width >= 330 ? Words.minutes(card.state.remaining_s) : ""
        color: Autumn.second; font.pixelSize: 17
    }
}
