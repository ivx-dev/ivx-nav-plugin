import QtQuick

// Godwit's components/Card.qml, without its selection ring. Rounded panel; the light theme's soft shadow is a stretched
// 9-patch image rather than a blur, so cards cost nothing extra to draw.
Item {
    id: root
    property alias color: bg.color
    property real radius: 22
    property bool large: false
    default property alias content: bg.data

    BorderImage {
        visible: Theme.shadows
        anchors.fill: parent
        anchors.margins: -56
        source: root.large ? "../assets/shadow-lg.png" : "../assets/shadow.png"
        border { left: 80; right: 80; top: 80; bottom: 80 }
    }
    Rectangle {
        id: bg
        anchors.fill: parent
        radius: root.radius
        color: Theme.card
    }
}
