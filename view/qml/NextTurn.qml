import QtQuick
import "Words.js" as Words

// What comes next: its arrow, how far, onto which street. Without a position it says so and shows no distance.
Rectangle {
    id: next
    required property var state
    readonly property bool lost: state.fix !== "valid"
    readonly property var turn: state.next
    visible: !!turn && state.phase === "guiding"
    radius: 14
    color: Autumn.sheet
    border { width: 1; color: Autumn.line }
    implicitWidth: 280; implicitHeight: 76
    TurnSign {
        id: sign
        anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter }
        width: 46; height: 46
        turn: next.turn ? next.turn.turn : ""
        color: next.lost ? Autumn.dim : Autumn.accent
    }
    Column {
        anchors { left: sign.right; leftMargin: 14; right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }
        Text {
            objectName: "distance"
            width: parent.width; elide: Text.ElideRight
            text: next.lost ? "No position" : next.turn ? Words.distance(next.turn.in_m) : ""
            textFormat: Text.PlainText
            color: next.lost ? Autumn.second : Autumn.lit
            font { pixelSize: next.lost ? 22 : 30; weight: Font.DemiBold }
        }
        Text {
            objectName: "road"
            width: parent.width; elide: Text.ElideRight
            text: next.turn ? next.turn.road : ""
            textFormat: Text.PlainText
            color: Autumn.second
            font.pixelSize: 18
        }
    }
}
