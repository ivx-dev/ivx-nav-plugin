import QtQuick
import Navigation.Items
import "Guide.js" as Guide

// On Home: the next turn in a line, no map; the parts of the manoeuvre card, smaller. Any width from 215 on. While it guides
// nowhere it is as IVI Core's own small cards there (catalog Frame.qml, Line.qml): the sign on its disc, the title in bold and what is
// so behind it, on one baseline. Godwit has no such card.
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
    readonly property string so: state.phase === "arrived" ? "arrived at " + state.destination : state.maps === false ? "no maps installed"
        : state.problem ? Guide.problem(state.problem).replace(/^No /, "no ") : "no destination"
    Rectangle {
        id: sign
        objectName: "sign"
        anchors { verticalCenter: parent.verticalCenter; horizontalCenter: parent.left; horizontalCenterOffset: 26.5 }     // its middle under the others'
        width: card.guiding ? 40 : 33; height: width; radius: width / 2
        color: card.guiding && !card.lost ? Guide.urgent(Guide.urgency(card.state.next)) : card.ground
        Icon { anchors.centerIn: parent; size: card.guiding ? 24 : 20; name: card.guiding ? Guide.icon(card.state.next) : "navigation"; color: card.guiding && !card.lost ? "#000000" : card.guiding ? card.second : card.words }
    }
    Num {
        id: far
        objectName: "distance"
        anchors { left: parent.left; leftMargin: 53; verticalCenter: parent.verticalCenter }
        text: !card.guiding ? "" : card.lost ? "No position" : card.state.next ? Guide.distance(card.state.next.in_m) : ""
        color: card.words
        font { pixelSize: card.lost ? 18 : 24; weight: Font.DemiBold }
    }
    Label {
        id: title
        objectName: "title"
        anchors { left: parent.left; leftMargin: 53; verticalCenter: parent.verticalCenter }
        text: card.guiding ? "" : "Navigation: "
        color: card.words; font { pixelSize: 18; weight: Font.DemiBold }
    }
    Label {
        objectName: "road"
        anchors { left: card.guiding ? far.right : title.right; leftMargin: card.guiding && far.text ? 10 : 0; right: left.left; rightMargin: 10; baseline: card.guiding ? far.baseline : title.baseline }
        elide: Text.ElideRight
        text: card.guiding ? (card.state.next ? card.state.next.road : "") : card.so
        color: card.guiding ? card.second : card.words; font { pixelSize: 18; weight: card.guiding ? Font.DemiBold : Font.Normal }
    }
    Num {
        id: left
        anchors { right: parent.right; rightMargin: 14; baseline: far.baseline }
        text: card.guiding && !card.lost && card.width >= 330 ? Guide.minutes(card.state.remaining_s) : ""
        color: card.second; font.pixelSize: 18
    }
}
