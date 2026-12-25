import QtQuick

// Godwit's apps/NavApp.qml at the sizes of our places: the middle's 894 or 439 by 326, and through `Pane` the pane's four.
// Its margins and sizes are kept; what differs, and why, is in README.md.
Item {
    id: panel
    required property var state
    property var route: []
    property string style
    property alias map: map
    property alias search: search
    // Kept free in each upper corner, for the shell's two signs.
    property size corner: Qt.size(0, 0)
    // What a person asked for: search (the words), preview (a place), start (a preview), stop
    signal asked(string what, var value)

    readonly property bool narrow: width < 600
    readonly property bool roomy: width >= 900 || (width >= 800 && !corner.width)
    readonly property real side: corner.width ? corner.width + 4 : 20
    readonly property bool guiding: state.phase === "guiding"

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
        state: panel.state; route: panel.route; style: panel.style
        // Centred; at the narrow sizes in the middle of what the cards leave
        anchor: panel.narrow ? Qt.point(0.42, 0.59) : Qt.point(0.5, 0.5)
    }
    Label {
        objectName: "fault"
        visible: panel.style === "" || (map.canvas.failed && !map.canvas.loaded)
        anchors.centerIn: parent
        text: panel.style === "" ? "No map installed" : "The map cannot be read"
        color: Theme.tx2
        font.pixelSize: 17
    }
    // Credit the map data requires (ODbL, OpenMapTiles CC BY)
    Label {
        objectName: "credit"
        visible: panel.style !== ""
        anchors { right: parent.right; rightMargin: 20; bottom: parent.bottom; bottomMargin: 2 }
        text: "© OpenMapTiles © OpenStreetMap contributors"
        color: Theme.tx2
        font.pixelSize: 11
        style: Text.Outline
        styleColor: Theme.bg
    }

    Manoeuvre {
        id: turn
        objectName: "manoeuvre"
        state: panel.state
        short: panel.narrow
        x: panel.narrow ? 20 : panel.side
        y: !panel.narrow ? 16 : panel.corner.height ? panel.corner.height + 4 : 8
        width: panel.narrow ? panel.width - 40 : Math.min(380, panel.width - 2 * panel.side - 56 - 12)
    }

    // Search: a round button where the manoeuvre card leaves no room for its words; narrow, below that card at the left
    Tile {
        id: pill
        objectName: "search"
        readonly property bool below: panel.narrow && turn.visible
        readonly property bool small: below || (!panel.roomy && !panel.narrow)
        x: below ? 20 : panel.width - panel.side - width
        y: below ? turn.y + turn.height + 8 : panel.narrow ? 4 : 16
        width: small ? 56 : Math.min(300, panel.width - 2 * panel.side)
        height: 56
        radius: 28
        large: true
        Icon { x: pill.small ? 17 : 20; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 22; color: Theme.tx2 }
        Label { visible: !pill.small; x: 54; anchors.verticalCenter: parent.verticalCenter; text: panel.guiding ? "Change destination" : "Where to?"; color: Theme.tx2; font.pixelSize: 18 }
        TapHandler { onTapped: search.open() }
    }

    Arrival {
        id: arrival
        objectName: "arrival"
        state: panel.state
        x: 20
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16
        most: controls.x - 12 - x
        onEnded: panel.asked("stop", null)
    }

    // Zoom on the left, the views on the right, Recenter nearest the corner. Narrow: the views alone, a pinch zooms.
    Grid {
        id: controls
        anchors { right: parent.right; rightMargin: 20; bottom: parent.bottom; bottomMargin: 16 }
        columns: panel.narrow ? 1 : 2
        columnSpacing: 20
        rowSpacing: panel.height < 400 ? 10 : 20
        MapButton { objectName: "closer"; visible: !panel.narrow; icon: "chevron-back"; rotation: 90; onTapped: map.zoomBy(1) }
        MapButton { objectName: "up"; label: map.headingUp ? "" : "N"; icon: map.headingUp ? "navigate" : ""; onTapped: map.headingUp = !map.headingUp }
        MapButton { objectName: "farther"; visible: !panel.narrow; icon: "chevron-forward"; rotation: 90; onTapped: map.zoomBy(-1) }
        MapButton { objectName: "view"; label: map.threeD ? "2D" : "3D"; onTapped: map.threeD = !map.threeD }
        Item { visible: !panel.narrow; width: 56; height: 56 }
        MapButton { objectName: "recenter"; icon: "locate"; onTapped: map.recenter() }
    }

    Search {
        id: search
        objectName: "searching"
        anchors.fill: parent
        state: panel.state
        corner: panel.corner
        onAsked: (what, value) => panel.asked(what, value)
    }
}
