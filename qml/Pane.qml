import QtQuick

// The left pane, edge to edge: 455, 910 or 1280 (640 beside a small Nina) by 400. Over the middle its upper corners are the shell's.
Item {
    id: pane
    required property QtObject model
    property bool closable: false
    property bool foldable: false
    property bool cornered: false
    signal close
    signal fold
    readonly property alias place: place
    Service { id: service; model: pane.model; mapsOpen: place.mapsShown }
    Place {
        id: place
        anchors.fill: parent
        corner: Qt.size(100, 60)
        state: service.state; route: service.route; style: service.style; maps: service.maps
        shell: pane.model
        onAsked: (what, value) => service.ask(what, value)
    }
    Signs { visible: !place.search.visible || place.mapsShown; foldable: pane.foldable; closable: pane.closable; cornered: pane.cornered; onFold: pane.fold(); onClose: pane.close() }
}
