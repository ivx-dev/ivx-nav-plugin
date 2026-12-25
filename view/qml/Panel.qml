import QtQuick

// The map and its guidance at any size: the middle's 894 or 439 by 326, and through `Pane` the pane's three.
Item {
    id: panel
    required property var state
    property var route: []
    property string style
    property alias map: map
    // Kept free in each upper corner, for the shell's two signs.
    property size corner: Qt.size(0, 0)
    readonly property bool narrow: width < 600

    NavMap {
        id: map
        anchors.fill: parent
        state: panel.state; route: panel.route; style: panel.style
        anchor: panel.narrow ? Qt.point(0.5, 0.74) : Qt.point(0.6, 0.74)
    }
    NextTurn {
        id: next
        state: panel.state
        x: panel.narrow ? 12 : Math.max(12, panel.corner.width + 4)
        y: panel.narrow ? panel.corner.height + (panel.corner.height ? 4 : 12) : 12
        width: panel.narrow ? panel.width - 24 : 300
    }
    Trip {
        state: panel.state
        x: panel.narrow ? (panel.width - width) / 2 : next.x
        anchors { bottom: parent.bottom; bottomMargin: panel.narrow ? 22 : 14 }
    }
    Rectangle {
        objectName: "back"
        visible: !map.follow
        anchors { right: parent.right; rightMargin: 14; bottom: parent.bottom; bottomMargin: panel.narrow ? 72 : 24 }
        width: 56; height: 56; radius: 28
        color: Autumn.sheet
        border { width: 1; color: Autumn.line }
        TurnSign { anchors.centerIn: parent; width: 26; height: 26; turn: "straight"; color: Autumn.accent }
        TapHandler { onTapped: map.follow = true }
    }
}
