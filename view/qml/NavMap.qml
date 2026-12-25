import QtQuick
import "Guide.js" as Guide

// Godwit's apps/NavMap.qml on our own map item, for the gate and the even movement between two positions: the route's
// line and the vehicle as there; the camera's movements with their lengths. No trails and no recording.
Item {
    id: map
    required property var state
    property var route: []
    property string style
    property alias canvas: canvas
    property alias follow: canvas.follow
    property point anchor: Qt.point(0.5, 0.5)   // where the vehicle stands
    property bool threeD: false
    property bool headingUp: false
    property int level: 15                      // the zoom the buttons go from
    property QtObject kept: null                // these three, for the next map
    Component.onCompleted: {
        if (kept && kept.level) { headingUp = kept.headingUp; threeD = kept.threeD; level = kept.level }
        else if (guiding) level = Guide.zoomFor(state.next)
        canvas.zoom = level
        made = true
    }
    property bool made: false
    onHeadingUpChanged: if (kept) kept.headingUp = headingUp
    onThreeDChanged: if (kept) kept.threeD = threeD
    onLevelChanged: if (kept) kept.level = level
    readonly property int least: 3
    readonly property int most: 18
    clip: true

    function zoomBy(d) { level = Math.min(most, Math.max(least, level + d)); canvas.zoom = level }
    function recenter() { canvas.follow = true }
    // Starting guidance: following, zoomed for how far off the first manoeuvre is
    readonly property bool guiding: state.phase === "guiding"
    onGuidingChanged: if (made && guiding) { canvas.follow = true; level = Guide.zoomFor(state.next); canvas.zoom = level }

    MapCanvas {
        id: canvas
        objectName: "canvas"
        anchors.fill: parent
        style: map.style
        route: map.route
        fix: map.state.fix === "none" || map.state.latitude === undefined ? undefined
             : { latitude: map.state.latitude, longitude: map.state.longitude, heading: map.state.heading }
        anchor: map.anchor
        zoom: 15
        pitch: map.threeD ? 55 : 0
        turned: map.headingUp ? 1 : 0
        Behavior on zoom { NumberAnimation { duration: 200 } }
        Behavior on pitch { NumberAnimation { duration: 300 } }
        Behavior on turned { NumberAnimation { duration: 400 } }
    }
    FrameAnimation { running: canvas.moving && map.visible; onTriggered: canvas.step() }

    // The vehicle, or the last place it is known to have been.
    Item {
        objectName: "vehicle"
        x: canvas.vehicle.x; y: canvas.vehicle.y
        visible: map.state.fix === "valid" || map.state.fix === "expired"
        opacity: map.state.fix === "valid" ? 1 : 0.45
        Rectangle { anchors.centerIn: parent; width: 40; height: 40; radius: 20; color: "#52A441"; opacity: 0.22 }
        Rectangle { anchors.centerIn: parent; width: 28; height: 28; radius: 14; color: "#ffffff" }
        Rectangle { anchors.centerIn: parent; width: 20; height: 20; radius: 10; color: "#52A441" }
    }
    DragHandler { target: null; onTranslationChanged: by => canvas.drag(Qt.point(by.x, by.y)) }
    PinchHandler { id: pinch; target: null; grabPermissions: PointerHandler.TakeOverForbidden; onScaleChanged: by => map.pinched(by, pinch.centroid.position) }
    WheelHandler { id: wheel; onWheel: e => map.pinched(Math.pow(2, e.angleDelta.y / 480), wheel.point.position) }
    function pinched(by, about) { canvas.pinch(by, about); level = Math.round(canvas.zoom) }
}
