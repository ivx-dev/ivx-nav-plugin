import QtQuick
import QtTest
import NavigationView

// The map of the invented town with a finger on it. It asks nothing of the network.
TestCase {
    id: test
    name: "Map"
    when: windowShown
    width: 910; height: 400
    visible: true
    property var drive: bench.drive()
    property int asked: -1                              // before the map is made: other tests here ask
    Pane { id: pane; width: 910; height: 400; state: test.drive.state; route: test.drive.route; style: "" }

    function initTestCase() {
        asked = bench.requests() + bench.refused()
        pane.style = bench.town()
        tryCompare(pane.map.canvas, "loaded", true, 10000)
    }
    function init() {
        drive.lost = false; drive.metres = 0
        pane.width = 910
        pane.map.follow = true
        tryCompare(pane.map.canvas, "moving", false, 3000)
    }
    function test_vehicle_stands_at_its_anchor_data() { return [{ tag: "455", w: 455 }, { tag: "640", w: 640 }, { tag: "910", w: 910 }] }
    function test_vehicle_stands_at_its_anchor(row) {
        pane.width = row.w
        drive.metres = 700
        tryCompare(pane.map.canvas, "moving", false, 3000)
        const at = pane.map.canvas.vehicle, to = pane.map.anchor
        fuzzyCompare(at.x, to.x * row.w, 2); fuzzyCompare(at.y, to.y * 400, 2)
    }
    function test_heading_is_up() {
        drive.metres = 1300                             // eastwards
        tryCompare(pane.map.canvas, "moving", false, 3000)
        fuzzyCompare(pane.map.canvas.vehicleAngle, 0, 1)
        verify(Math.abs(pane.map.canvas.bearing - drive.state.heading) % 360 < 1)
    }
    function test_hand_stops_following_and_sign_brings_it_back() {
        const back = findChild(pane, "back")
        verify(!back.visible)
        mouseDrag(pane, 600, 150, 120, 60)
        verify(!pane.map.follow); verify(back.visible)
        mouseClick(back)
        verify(pane.map.follow)
    }
    function test_lost_position() {
        drive.metres = 500
        const before = drive.state.latitude
        drive.lost = true
        drive.metres = 900
        compare(drive.state.latitude, before)
        compare(findChild(pane, "distance").text, "No position")
    }
    function test_corners_are_the_shells() {
        for (const w of [455, 640, 910, 1280]) {
            pane.width = w
            for (const name of ["distance", "road", "destination"]) {
                const t = findChild(pane, name), p = t.mapToItem(pane, 0, 0)
                verify(p.y >= 60 || (p.x >= 100 && p.x + t.width <= w - 100), name + " at " + w)
            }
        }
    }
    function test_nothing_is_asked_of_the_network() { 
        drive.metres = 2000
        tryCompare(pane.map.canvas, "moving", false, 3000)
        compare(bench.requests() + bench.refused(), asked)
    }
}
