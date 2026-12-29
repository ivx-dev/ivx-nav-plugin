import QtQuick
import Navigation.Items
import "Guide.js" as Guide

// Turn by turn in a third of the screen: no map. Laid out by us from Godwit's elements: its manoeuvre card, larger, with
// "Then", its card of the arrival with End, its search.
Item {
    id: view
    required property var state
    property size corner: Qt.size(0, 0)
    signal asked(string what, var value)
    signal searching
    signal mapping                      // the maps of this car are wanted
    readonly property bool guiding: state.phase === "guiding"
    readonly property real under: 68      // the corners and the search
    readonly property real gap: height < 400 ? 8 : 16

    SearchPill {
        guiding: view.guiding
        x: view.corner.width ? view.corner.width + 4 : 20
        y: 4
        width: view.width - 2 * x
        onTapped: view.searching()
    }
    Manoeuvre {
        id: turn
        objectName: "manoeuvre"
        state: view.state
        big: true
        x: 20; y: view.under
        width: view.width - 40
        // All that the arrival leaves
        tall: view.height - y - 72 - 2 * view.gap
    }
    Arrival {
        objectName: "arrival"
        state: view.state
        visible: view.guiding
        x: 20
        anchors.bottom: parent.bottom
        anchors.bottomMargin: view.gap
        width: view.width - 40
        most: width
        onEnded: view.asked("stop", null)
    }
    // Nobody is guided: there, no way, or nothing asked for
    Column {
        objectName: "idle"
        visible: !view.guiding
        anchors { left: parent.left; right: parent.right; margins: 20 }
        y: view.under + (view.height - view.under - height) / 2 - 8
        spacing: 14
        readonly property bool there: view.state.phase === "arrived"
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 96; height: 96; radius: 24
            color: parent.there ? Theme.acc : Theme.track
            Icon { anchors.centerIn: parent; size: 56; name: parent.parent.there ? "flag" : "navigate"; color: parent.parent.there ? Theme.inkOnAcc : Theme.tx2 }
        }
        Label {
            objectName: "say"
            width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
            text: parent.there ? "You have arrived" : view.state.maps === false ? "No maps installed" : view.state.problem ? Guide.problem(view.state.problem) : "No destination"
            font.pixelSize: 30; font.weight: Font.DemiBold
        }
        Label {
            objectName: "where"
            width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
            visible: text !== ""
            text: view.state.destination && (parent.there || view.state.problem) ? view.state.destination : view.state.fix !== "valid" ? "No position" : ""
            color: Theme.tx2; font.pixelSize: 20; font.weight: Font.DemiBold
        }
        MapsButton {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: view.state.maps === false && !parent.there
            onTapped: view.mapping()
        }
    }
}
