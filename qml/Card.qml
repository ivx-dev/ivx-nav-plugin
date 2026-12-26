import QtQuick

// On Home.
Item {
    id: card
    required property QtObject model
    implicitHeight: 56
    Service { id: service; model: card.model; lined: false }
    Rectangle { anchors.fill: parent; radius: 14; color: Theme.bg; border.color: Qt.rgba(233 / 255, 221 / 255, 211 / 255, 0.18) }    // the frame of every small card on Home
    Line { anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter } state: service.state }
}
