import QtQuick

// Godwit's apps/NavApp.qml from 640 wide on. Its margins and sizes are kept; what differs, and why, is in README.md.
Item {
    id: view
    required property var state
    property var route: []
    property string style
    property size corner: Qt.size(0, 0)
    property alias kept: map.kept
    property alias map: map
    signal asked(string what, var value)
    signal searching
    readonly property bool roomy: width >= 900 || (width >= 800 && !corner.width)
    readonly property real side: corner.width ? corner.width + 4 : 20

    // Round map button
    component MapButton: Tile {
        id: mb
        property string icon
        property string label
        signal tapped
        width: 56
        height: 56
        radius: 28
        large: true
        Icon { visible: mb.icon !== ""; anchors.centerIn: parent; name: mb.icon; color: Theme.tx; size: 26 }
        Num { visible: mb.label !== ""; anchors.centerIn: parent; text: mb.label; font.pixelSize: 16; font.weight: Font.Bold }
        TapHandler { onTapped: mb.tapped() }
    }

    Rectangle { anchors.fill: parent; color: Theme.track }
    NavMap {
        id: map
        anchors.fill: parent
        state: view.state; route: view.route; style: view.style
    }
    Label {
        objectName: "fault"
        visible: view.style === "" || (map.canvas.failed && !map.canvas.loaded)
        anchors.centerIn: parent
        text: view.style === "" ? "No map installed" : "The map cannot be read"
        color: Theme.tx2
        font.pixelSize: 17
    }
    // Credit the map data requires (ODbL, OpenMapTiles CC BY)
    Label {
        objectName: "credit"
        visible: view.style !== ""
        anchors { right: parent.right; rightMargin: 20; bottom: parent.bottom; bottomMargin: 2 }
        text: "© OpenMapTiles © OpenStreetMap contributors"
        color: Theme.tx2
        font.pixelSize: 11
        style: Text.Outline
        styleColor: Theme.bg
    }
    Manoeuvre {
        objectName: "manoeuvre"
        state: view.state
        x: view.side; y: 16
        width: Math.min(380, view.width - 2 * view.side - 56 - 12)
    }
    SearchPill {
        small: !view.roomy
        guiding: view.state.phase === "guiding"
        x: view.width - view.side - width; y: 16
        width: small ? 56 : 300
        onTapped: view.searching()
    }
    Arrival {
        objectName: "arrival"
        state: view.state
        x: 20
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16
        most: controls.x - 12 - x
        onEnded: view.asked("stop", null)
    }
    // Zoom on the left, the views on the right, Recenter nearest the corner
    Grid {
        id: controls
        anchors { right: parent.right; rightMargin: 20; bottom: parent.bottom; bottomMargin: 16 }
        columns: 2
        columnSpacing: 20
        rowSpacing: view.height < 400 ? 10 : 20
        MapButton { objectName: "closer"; icon: "chevron-back"; rotation: 90; onTapped: map.zoomBy(1) }
        MapButton { objectName: "up"; label: map.headingUp ? "" : "N"; icon: map.headingUp ? "navigate" : ""; onTapped: map.headingUp = !map.headingUp }
        MapButton { objectName: "farther"; icon: "chevron-forward"; rotation: 90; onTapped: map.zoomBy(-1) }
        MapButton { objectName: "view"; label: map.threeD ? "2D" : "3D"; onTapped: map.threeD = !map.threeD }
        Item { width: 56; height: 56 }
        MapButton { objectName: "recenter"; icon: "locate"; onTapped: map.recenter() }
    }
}
