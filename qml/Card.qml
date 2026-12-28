import QtQuick

// On Home.
Item {
    id: card
    required property QtObject model
    implicitHeight: 56
    // Home is the System UI's, so the card draws in its colours, day or night (ivx-docs IVX-HMI-DAY, IVX-HMI-VIEW §5: the
    // scheme IVI Core gives every plugin's model). The full view keeps the navigation's own look (Theme.qml).
    readonly property var scheme: card.model && card.model.scheme && card.model.scheme.bg !== undefined ? card.model.scheme : null
    Service { id: service; model: card.model; lined: false }
    readonly property alias frame: frame
    readonly property alias line: line
    Rectangle {     // the frame of every small card on Home, as IVI Core's own (catalog Frame.qml: the ground, a line of base02/base2)
        id: frame
        anchors.fill: parent; radius: 14
        color: card.scheme ? card.scheme.bg : Theme.bg
        border.color: card.scheme ? card.scheme.line : Qt.rgba(233 / 255, 221 / 255, 211 / 255, 0.18)
    }
    Line { id: line; anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter } state: service.state; scheme: card.scheme }
}
