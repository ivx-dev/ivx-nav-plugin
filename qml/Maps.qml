import QtQuick
import Navigation.Items
import "Guide.js" as Guide

// The panel of the navigation's settings: the maps of this car by region. It knows nothing by itself: `maps` is the presenter's (NavMaps), and every
// button is a wish. Nothing is fetched before one is pressed.
Rectangle {
    id: panel
    property var maps: null             // not known yet
    property size corner: Qt.size(0, 0)
    property bool leaves: true          // false: the shell's menu leads away
    signal asked(string what, var value)
    signal leave
    readonly property bool narrow: width < 700
    readonly property var rows: maps ? maps.maps || [] : []
    readonly property bool busy: !!maps && (maps.looking === true || rows.some(m => m.is === "loading" || m.is === "checking"))   // one at a time
    property string removing: ""        // asked once before it goes
    color: Theme.bg

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: w => w.accepted = true }

    component Press: Rectangle {
        id: press
        property string text
        property bool strong: false
        property bool danger: false
        property bool open: true
        signal tapped
        width: words.implicitWidth + 40; height: 48; radius: 24
        opacity: open ? 1 : 0.4
        color: tap.pressed ? Theme.accSoft : danger ? Theme.heat : strong ? Theme.acc : Theme.track
        Label { id: words; anchors.centerIn: parent; text: press.text; font.pixelSize: 17; font.weight: Font.DemiBold
                color: tap.pressed ? Theme.tx : press.danger ? Theme.inkOnAlert : press.strong ? Theme.inkOnAcc : Theme.tx }
        TapHandler { id: tap; enabled: press.open; onTapped: press.tapped() }
    }

    Item {
        id: head
        readonly property real side: Math.max(20, panel.corner.width + 4)
        x: side; y: panel.corner.height ? 4 : 12
        width: panel.width - 2 * side; height: 56
        Press {
            id: back
            objectName: "mapsBack"
            visible: panel.leaves
            anchors.verticalCenter: parent.verticalCenter
            text: "Back"
            onTapped: panel.leave()
        }
        Label {
            x: back.visible ? back.width + 14 : 0
            visible: !panel.narrow
            anchors.verticalCenter: parent.verticalCenter
            text: "Maps"; font.pixelSize: 24; font.weight: Font.DemiBold
        }
        Press {
            objectName: "look"
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            text: panel.maps && panel.maps.looking ? "Looking…" : "Look for maps"
            strong: panel.rows.length === 0
            open: !!panel.maps && !panel.busy && panel.maps.problem !== "no_folder"
            onTapped: panel.asked("maps_look", null)
        }
    }
    Label {
        id: problem
        objectName: "mapsProblem"
        readonly property string of: panel.maps && panel.maps.problem_region ? (panel.rows.find(m => m.region === panel.maps.problem_region) || { name: "" }).name : ""
        x: 24; y: head.y + head.height + 6
        width: panel.width - 48
        visible: text !== ""
        text: { const why = panel.maps ? Guide.mapsProblem(panel.maps) : ""; return why && of ? (panel.maps.problem_part ? Guide.partName(of) : of) + ": " + why : why }
        color: Theme.heat
        font.pixelSize: 17; font.weight: Font.DemiBold
        wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
    }
    ListView {
        id: list
        objectName: "mapsList"
        anchors { left: parent.left; right: parent.right; top: problem.visible ? problem.bottom : head.bottom; bottom: credit.top; leftMargin: 20; rightMargin: 20; topMargin: 6; bottomMargin: 4 }
        clip: true
        spacing: 8
        boundsBehavior: Flickable.StopAtBounds
        model: panel.rows.length
        delegate: Rectangle {
            id: row
            required property int index
            readonly property var m: panel.rows[index] || ({})
            readonly property string key: (m.region || "") + (m.part ? ".search" : "")
            readonly property var which: m.part ? { region: m.region, part: true } : m.region
            readonly property bool asks: panel.removing !== "" && panel.removing === key && (m.is === "here" || m.is === "stopped")
            objectName: "map." + key + (m.is === "disk" ? ".disk" : "")
            width: list.width; height: panel.narrow ? 112 : 68
            radius: 18
            color: Theme.card
            border.width: Theme.dark ? 0 : 1; border.color: Theme.track
            clip: true
            Rectangle {     // how far it is
                visible: row.m.is === "loading" || row.m.is === "stopped"
                anchors { left: parent.left; bottom: parent.bottom }
                height: 4; width: parent.width * (row.m.percent || 0) / 100; color: row.m.is === "loading" ? Theme.acc : Theme.tx2
            }
            Column {
                x: 18
                y: panel.narrow ? 8 : (row.height - height) / 2
                width: (panel.narrow ? row.width : presses.x) - 30
                Label { objectName: "title"; width: parent.width; elide: Text.ElideRight; font.pixelSize: 19; font.weight: Font.DemiBold
                        text: (row.m.part ? Guide.partName(row.m.name) : row.m.name || "") + (row.m.shown ? " · in use" : "") }
                Label { objectName: "says"; width: parent.width; elide: Text.ElideRight; color: Theme.tx2; font.pixelSize: 15
                        text: row.asks ? row.m.part ? "Throw away what came?" : "Remove it from the car?" : Guide.mapSays(row.m) }
            }
            Row {
                id: presses
                anchors { right: parent.right; rightMargin: 12; bottom: parent.bottom; bottomMargin: panel.narrow ? 8 : 10 }
                spacing: 8
                Press { objectName: "load"; visible: !row.asks && (row.m.is === "offered" || row.m.is === "stopped" || (row.m.is === "here" && row.m.newer !== "" && row.m.newer !== undefined))
                        strong: true; open: !panel.busy; text: row.m.is === "stopped" ? "Go on" : row.m.is === "here" || row.m.part ? "Update" : "Load"
                        onTapped: panel.asked("map_load", row.which) }
                Press { objectName: "stop"; visible: row.m.is === "loading" || row.m.is === "checking"; text: "Stop"; onTapped: panel.asked("map_stop", null) }
                Press { objectName: "choose"; text: "Use"
                        visible: !row.asks && !row.m.shown && !row.m.chosen && (row.m.is === "here" || row.m.is === "disk")
                        onTapped: panel.asked("map_choose", row.m.region) }
                Press { objectName: "remove"; visible: !row.asks && (row.m.is === "here" || row.m.is === "stopped"); text: "Remove"; onTapped: panel.removing = row.key }
                Press { objectName: "yes"; visible: row.asks; danger: true; text: "Remove"; onTapped: { panel.removing = ""; panel.asked("map_remove", row.which) } }
                Press { objectName: "keep"; visible: row.asks; text: "Keep"; onTapped: panel.removing = "" }   // where "Remove" was: a second tap there removes nothing
            }
        }
    }
    Label {
        objectName: "mapsEmpty"
        visible: !!panel.maps && panel.rows.length === 0 && !panel.maps.problem
        anchors.centerIn: list
        text: panel.maps && panel.maps.listed ? "There is no map to load" : "No map on the car"
        color: Theme.tx2; font.pixelSize: 19
    }
    Label {
        id: credit
        objectName: "mapsCredit"
        anchors { right: parent.right; rightMargin: 20; bottom: parent.bottom; bottomMargin: 2 }
        visible: panel.rows.length > 0
        height: 16
        width: Math.min(implicitWidth, panel.width - 40); elide: Text.ElideRight
        text: [...new Set(panel.rows.map(m => m.attribution).filter(a => a))].join(" · ")
        color: Theme.tx2; font.pixelSize: 11
    }
}
