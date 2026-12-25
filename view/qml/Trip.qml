import QtQuick
import "Words.js" as Words

// Where to, how long still, how far.
Rectangle {
    id: trip
    objectName: "trip"
    required property var state
    readonly property bool there: state.phase === "arrived"
    visible: there || state.phase === "guiding"
    radius: height / 2
    color: Autumn.sheet
    border { width: 1; color: Autumn.line }
    implicitWidth: line.implicitWidth + 32; implicitHeight: 40
    Row {
        id: line
        anchors.centerIn: parent
        spacing: 12
        Text {
            visible: !trip.there
            text: trip.state.fix === "valid" ? Words.minutes(trip.state.remaining_s) : "–"
            color: Autumn.lit; font { pixelSize: 19; weight: Font.DemiBold }
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            visible: !trip.there
            text: trip.state.fix === "valid" ? Words.distance(trip.state.remaining_m) : "–"
            color: Autumn.second; font.pixelSize: 17
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            objectName: "destination"
            width: Math.min(implicitWidth, Math.max(40, (trip.parent ? trip.parent.width : 400) - 260)); elide: Text.ElideRight
            text: (trip.there ? "You are there: " : "") + (trip.state.destination || "")
            textFormat: Text.PlainText
            color: Autumn.second; font.pixelSize: 17
            anchors.verticalCenter: parent.verticalCenter
        }
    }
}
