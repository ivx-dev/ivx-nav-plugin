import QtQuick

// Navigation in a place of the shell: at the first step, a third of the screen, turn by turn, without a map (`Turns`); from there on the
// map (`MapFace`; not Simple and Full, which Core would load by itself as roots). Two faces of one state: a drive goes on when the place is made wider or narrower. The map does not live
// while it is not shown; how it was looked at is kept here.
Item {
    id: panel
    required property var state
    property var route: []
    property string style
    // Kept free in each upper corner, for the shell's two signs.
    property size corner: Qt.size(0, 0)
    // The shell's step of the pane decides and not its width: the first step (455, or 640 beside a small Nina) is a third.
    // Its size class will say so; until then this one width does.
    readonly property int fullFrom: 700
    property bool simple: width < fullFrom
    // Turn by turn is for a drive; before one is asked for, the map at the car's place is there too.
    readonly property bool turns: simple && (state.phase === "guiding" || state.phase === "arrived" || state.maps === false)
    // What a person asked for: search (the words), preview (a place), start (a preview), drop (it), stop (what is guided),
    // keep (its destination, or not any more), forget (a place; none: the history)
    signal asked(string what, var value)

    readonly property var map: full.item ? full.item.map : null
    property alias search: search
    QtObject { id: memory; property int level: 0; property bool headingUp: false; property bool threeD: false }

    Rectangle { anchors.fill: parent; color: Theme.bg }
    Loader {
        id: full
        anchors.fill: parent
        active: !panel.turns
        sourceComponent: MapFace {
            state: panel.state; route: panel.route; style: panel.style; corner: panel.corner; kept: memory
            onAsked: (what, value) => panel.asked(what, value)
            onSearching: search.open()
        }
    }
    Loader {
        anchors.fill: parent
        active: panel.turns
        sourceComponent: Turns {
            state: panel.state; corner: panel.corner
            onAsked: (what, value) => panel.asked(what, value)
            onSearching: search.open()
        }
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
