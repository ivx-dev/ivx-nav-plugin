import QtQuick

// Opened in the middle, under the tabs: 894 by 326, or 439 beside the pane.
Item {
    id: panel
    required property QtObject model
    property bool closable: false
    signal close
    implicitHeight: 326
    readonly property alias place: place
    Service { id: service; model: panel.model }
    Place {
        id: place
        anchors.fill: parent
        corner: panel.closable ? Qt.size(60, 60) : Qt.size(0, 0)
        state: service.state; route: service.route; style: service.style
        onAsked: (what, value) => service.ask(what, value)
    }
    Signs { visible: !place.search.visible; closable: panel.closable; onClose: panel.close() }
}
