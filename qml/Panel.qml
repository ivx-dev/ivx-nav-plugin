import QtQuick

// Opened in the middle, under the tabs: 894 by 326, or 439 beside the pane.
Item {
    id: panel
    required property QtObject model
    property bool closable: false
    signal close
    implicitHeight: 326
    readonly property alias place: place
    Service { id: service; model: panel.model; mapsOpen: place.mapsShown }
    // The shell's menu has the maps as a node of ours; one that is older has none, and they are opened over the map.
    readonly property bool menued: typeof panel.model.view === "string" && typeof panel.model.askView === "function"
    Place {
        id: place
        anchors.fill: parent
        corner: panel.closable ? Qt.size(60, 60) : Qt.size(0, 0)
        state: service.state; route: service.route; style: service.style; maps: service.maps
        paged: panel.menued
        onMapsWanted: panel.model.askView("maps")
        Binding on mapsShown { when: panel.menued; value: panel.model.view === "maps" }
        onAsked: (what, value) => service.ask(what, value)
    }
    Signs { visible: !place.search.visible || place.mapsShown; closable: panel.closable; onClose: panel.close() }
}
