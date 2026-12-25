import QtQuick

// The map with the vehicle on it, and a hand's movements. A hand on it stops the following; `follow` brings it back.
Item {
    id: map
    required property var state
    property var route: []
    property string style
    property alias canvas: canvas
    property alias follow: canvas.follow
    property point anchor: Qt.point(0.5, 0.72)
    // The provider's marks, in its terms' order; empty for the invented town.
    property bool mapbox: style.startsWith("mapbox://")
    clip: true

    Rectangle { anchors.fill: parent; color: Autumn.ground }
    MapCanvas {
        id: canvas
        anchors.fill: parent
        style: map.style
        route: map.route
        fix: map.state.fix === "none" || map.state.latitude === undefined ? undefined
             : { latitude: map.state.latitude, longitude: map.state.longitude, heading: map.state.heading }
        anchor: map.anchor
        zoom: 16.2
        pitch: 45
    }
    FrameAnimation { running: canvas.moving && map.visible; onTriggered: canvas.step() }

    // The vehicle, or the last place it is known to have been.
    Item {
        x: canvas.vehicle.x; y: canvas.vehicle.y
        visible: map.state.fix === "valid" || map.state.fix === "expired"
        opacity: map.state.fix === "valid" ? 1 : 0.45
        Rectangle { anchors.centerIn: parent; width: 44; height: 44; radius: 22; color: Qt.alpha(Autumn.amber, 0.22) }
        Canvas {
            anchors.centerIn: parent
            width: 30; height: 34
            rotation: canvas.vehicleAngle
            onPaint: {
                const c = getContext("2d")
                c.reset(); c.beginPath()
                c.moveTo(15, 2); c.lineTo(28, 31); c.lineTo(15, 24); c.lineTo(2, 31); c.closePath()
                c.fillStyle = Autumn.lit; c.fill()
                c.lineWidth = 2; c.strokeStyle = Autumn.ground; c.stroke()
            }
        }
    }
    DragHandler { target: null; onTranslationChanged: by => canvas.drag(Qt.point(by.x, by.y)) }
    PinchHandler { id: pinch; target: null; onScaleChanged: by => canvas.pinch(by, pinch.centroid.position) }
    WheelHandler { id: wheel; onWheel: e => canvas.pinch(Math.pow(2, e.angleDelta.y / 480), wheel.point.position) }

    Text {
        objectName: "fault"
        anchors.centerIn: parent
        visible: canvas.failed && !canvas.loaded
        text: "The map did not load"
        color: Autumn.second; font.pixelSize: 18
    }
    Text {
        objectName: "marks"
        visible: map.mapbox
        anchors { right: parent.right; bottom: parent.bottom; margins: 4 }
        text: "© Mapbox  © OpenStreetMap  Improve this map"
        color: Autumn.second; style: Text.Outline; styleColor: Autumn.ground
        font.pixelSize: 11
    }
}
