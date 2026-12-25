import QtQuick

// On Home.
Item {
    id: card
    required property QtObject model
    implicitHeight: 56
    Service { id: service; model: card.model; lined: false }
    Rectangle { anchors.fill: parent; radius: 14; color: Theme.bg }
    Line { anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter } state: service.state }
}
