import QtQuick
import Navigation.View
import NavigationHost

// A stand-in for the shell: the view at the size of its place, with the shell's two signs drawn over the pane.
Window {
    id: window
    required property string view
    required property string mapStyle
    required property bool dark
    required property string query
    required property bool turned
    required property bool tilted
    required property int zoom
    property alias drive: drive
    property var map: place.item && place.item.map ? place.item.map : null
    property int from: 0                // so wide at first; `widen` gives it the whole window
    function widen() { from = 0 }
    visible: true
    color: "black"
    title: "Navigation: " + view
    Drive { id: drive }
    Component.onCompleted: {
        Theme.dark = dark
        if (!map) return
        map.headingUp = turned; map.threeD = tilted
        if (zoom) Qt.callLater(() => { map.level = zoom; map.canvas.zoom = zoom })
        if (query) Qt.callLater(() => { place.item.search.open(); place.item.search.type(query) })
    }
    Loader {
        id: place
        width: window.from || parent.width; height: parent.height
        sourceComponent: window.view === "card" ? card : window.view === "full" ? full : pane
    }
    Component { id: card; Rectangle { color: Theme.bg; Line { anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter } state: drive.state } } }
    Component { id: full; Place { state: drive.state; route: drive.route; style: window.mapStyle; onAsked: (what, value) => drive.ask(what, value) } }
    Component { id: pane; Place { corner: Qt.size(100, 60); state: drive.state; route: drive.route; style: window.mapStyle; onAsked: (what, value) => drive.ask(what, value) } }
    Repeater {
        model: window.view === "pane" ? [8, window.width - 42] : []
        Rectangle { required property int modelData; x: modelData; y: 8; width: 34; height: 34; radius: 17; color: "#33221a"; border.color: "#8c7d71" }
    }
    // Space: stop and go; L: the position lost and back; O: the whole way; F: follow again.
    Item {
        focus: true
        Keys.onPressed: e => {
            if (e.key === Qt.Key_Space) drive.running = !drive.running
            else if (e.key === Qt.Key_L) drive.lost = !drive.lost
            else if (e.key === Qt.Key_O && window.map) window.map.canvas.overview()
            else if (e.key === Qt.Key_F && window.map) window.map.follow = true
        }
    }
}
