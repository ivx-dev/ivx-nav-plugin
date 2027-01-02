import QtQuick
import QtTest
import Navigation.View

// The map of the invented town with a finger on it. It asks nothing of the network.
TestCase {
    id: test
    name: "Map"
    when: windowShown
    width: 910; height: 400
    visible: true
    property var drive: bench.drive()
    property int asked: -1                              // before the map is made: other tests here ask
    Place { corner: Qt.size(100, 60); id: pane; width: 910; height: 400; state: test.drive.state; route: test.drive.route; style: "" }

    function initTestCase() {
        asked = bench.held()
        pane.style = bench.town()
        tryCompare(pane.map.canvas, "loaded", true, 10000)
    }
    Component { id: maps; NavMap { width: 910; height: 400; state: ({ phase: "browsing", fix: "none" }) } }
    function test_region_until_there_is_a_place() {
        const style = Object.assign(JSON.parse(bench.town()), { center: [10.73, 59.92], zoom: 11.4 })
        const map = createTemporaryObject(maps, test, { style: JSON.stringify(style) })
        tryCompare(map.canvas, "loaded", true, 10000)
        compare(map.level, 11); tryCompare(map.canvas, "zoom", 11)
        verify(!map.canvas.placed)
        map.state = { phase: "browsing", fix: "valid", latitude: 59.915, longitude: 10.74, heading: 0 }
        compare(map.level, 15); tryCompare(map.canvas, "zoom", 15)
        tryCompare(map.canvas, "moving", false, 3000)
        fuzzyCompare(map.canvas.vehicle.x, 455, 2)
    }
    function init() {
        drive.lost = false; drive.metres = 0
        pane.width = 910
        pane.map.follow = true
        tryCompare(pane.map.canvas, "moving", false, 3000)
    }
    // The window beside it moves: the vehicle is at its place at every width. That the renderer is touched on the drawing thread
    // alone is not seen here: only a map library with its checks on, as the car's image has it, ends the program for that.
    function test_anotherWidthWhileItIsDrawn() {
        const map = createTemporaryObject(maps, test, { style: pane.map.style })
        tryCompare(map.canvas, "loaded", true, 10000)
        map.state = { phase: "browsing", fix: "valid", latitude: 59.915, longitude: 10.74, heading: 0 }
        for (const width of [455, 910, 1280, 910, 640, 455, 1280]) {
            map.width = width
            wait(60)
            tryCompare(map.canvas, "moving", false, 3000)
            tryVerify(() => Math.abs(map.canvas.vehicle.x - width * map.anchor.x) < 2, 3000, width + ": " + map.canvas.vehicle.x)
        }
    }
    // Day and night change while a hand has moved the map: it stays where it was, as near and as turned as it was, and the way is drawn.
    function test_day_and_night_keep_the_look_data() { return [{ tag: "to day", from: true }, { tag: "to night", from: false }] }
    function test_day_and_night_keep_the_look(row) {
        const at = { phase: "guiding", fix: "valid", latitude: 59.915, longitude: 10.74, heading: 90 }
        const map = createTemporaryObject(maps, test, { style: bench.town(row.from), state: at, headingUp: true, threeD: true,
                                                        route: [[59.915, 10.72], [59.915, 10.74], [59.915, 10.76]] })
        const canvas = map.canvas, light = c => c.r + c.g + c.b
        const looks = night => {                                // the corner's ground or house, and the way's green
            const seen = grabImage(map)
            let sum = 0, way = 0
            for (let x = 5; x < 900; x += 5) for (let y = 5; y < 395; y += 5) {
                const c = seen.pixel(x, y)
                sum += light(c)
                if (c.g > c.r + 0.15 && c.g > c.b + 0.15) ++way
            }
            return (sum / (179 * 78) < 1.2) === night && way > 20
        }
        tryCompare(canvas, "loaded", true, 10000)
        map.zoomBy(1)
        tryCompare(canvas, "zoom", map.level); tryCompare(canvas, "pitch", 55); tryCompare(canvas, "turned", 1); tryCompare(canvas, "moving", false, 3000)
        canvas.drag(Qt.point(120, 60)); canvas.pinch(1.2, Qt.point(300, 200))
        tryVerify(() => looks(row.from), 5000)
        const before = [canvas.vehicle.x, canvas.vehicle.y, canvas.zoom, canvas.bearing, canvas.pitch, map.level]
        verify(Math.abs(before[0] - 455) > 50)
        map.style = bench.town(!row.from)
        tryCompare(canvas, "loaded", true, 10000)
        tryVerify(() => looks(!row.from), 5000)
        const after = [canvas.vehicle.x, canvas.vehicle.y, canvas.zoom, canvas.bearing, canvas.pitch, map.level]
        for (let i = 0; i < 6; ++i) fuzzyCompare(after[i], before[i], 0.01, i + ": " + after + " was " + before)
        verify(!canvas.follow); compare(canvas.route.length, 3)
        map.recenter()
        tryCompare(canvas, "moving", false, 3000)
        tryVerify(() => Math.abs(canvas.vehicle.x - 455) < 2, 3000)
    }
    // Without a fix the map is of its region, or wherever a hand took it: not the region again with the other style.
    function test_day_and_night_before_there_is_a_place() {
        const of = night => JSON.stringify(Object.assign(JSON.parse(bench.town(night)), { center: [10.73, 59.92], zoom: 11.4 }))
        const map = createTemporaryObject(maps, test, { style: of(true) })
        tryCompare(map.canvas, "loaded", true, 10000)
        map.zoomBy(2)
        tryCompare(map.canvas, "zoom", 13)
        map.style = of(false)
        tryCompare(map.canvas, "loaded", true, 10000)
        compare(map.level, 13); compare(map.canvas.zoom, 13)
    }
    function settled() { tryCompare(pane.map.canvas, "moving", false, 3000); wait(450) }        // and its movements ended
    function test_vehicle_stands_at_its_anchor_data() { return [{ tag: "910", w: 910 }, { tag: "1280", w: 1280 }] }
    function test_vehicle_stands_at_its_anchor(row) {
        pane.width = row.w
        drive.metres = 700
        settled()
        const canvas = pane.map.canvas, to = pane.map.anchor
        tryVerify(() => Math.abs(canvas.vehicle.x - to.x * row.w) < 2 && Math.abs(canvas.vehicle.y - to.y * 400) < 2, 3000)
    }
    function test_north_or_heading_up() {
        drive.metres = 1300                             // eastwards
        settled()
        fuzzyCompare(pane.map.canvas.bearing, 0, 0.01)
        mouseClick(findChild(pane, "up"))
        // The turning takes 0.4 s, and longer where the machine is busy: waited for, not timed
        const off = () => Math.abs(pane.map.canvas.bearing - drive.state.heading) % 360
        tryVerify(() => Math.min(off(), 360 - off()) < 1, 3000)
        mouseClick(findChild(pane, "up"))
        tryVerify(() => Math.abs(pane.map.canvas.bearing) < 0.01, 3000)
    }
    function test_buttons() {
        const level = pane.map.level
        mouseClick(findChild(pane, "closer")); compare(pane.map.level, level + 1)
        mouseClick(findChild(pane, "farther")); mouseClick(findChild(pane, "farther")); compare(pane.map.level, level - 1)
        tryCompare(pane.map.canvas, "zoom", level - 1)
        mouseClick(findChild(pane, "view")); tryCompare(pane.map.canvas, "pitch", 55)
        mouseClick(findChild(pane, "view")); tryCompare(pane.map.canvas, "pitch", 0)
        for (let i = 0; i < 20; ++i) pane.map.zoomBy(1)
        compare(pane.map.level, 18)
        for (let i = 0; i < 20; ++i) pane.map.zoomBy(-1)
        compare(pane.map.level, 3)
        pane.map.zoomBy(12)
    }
    function test_hand_stops_following_and_recenter_brings_it_back() {
        mouseDrag(pane, 600, 150, 120, 60)
        verify(!pane.map.follow)
        const away = pane.map.canvas.vehicle.x
        verify(Math.abs(away - 455) > 50)
        mouseClick(findChild(pane, "recenter"))
        verify(pane.map.follow)
        settled()
        fuzzyCompare(pane.map.canvas.vehicle.x, 455, 2)
    }
    function test_lost_position() {
        drive.metres = 500
        const before = drive.state.latitude
        drive.lost = true
        drive.metres = 900
        compare(drive.state.latitude, before)
        compare(findChild(pane, "distance").text, "No position")
    }
    function test_narrower_and_wider() {
        drive.metres = 600
        mouseClick(findChild(pane, "view")); mouseClick(findChild(pane, "closer"))
        const level = pane.map.level, said = findChild(pane, "distance").text
        pane.width = 455
        verify(pane.map === null)
        compare(findChild(pane, "distance").text, said)         // the same drive
        drive.metres = 700
        pane.width = 910
        tryCompare(pane.map.canvas, "loaded", true, 10000)
        compare(pane.map.level, level); verify(pane.map.threeD)  // looked at as before
        settled()
        fuzzyCompare(pane.map.canvas.vehicle.x, 455, 2)
        mouseClick(findChild(pane, "view")); mouseClick(findChild(pane, "farther"))
    }
    // How often the map is drawn: each picture of it is dear on the car's board (README.md, "How often the map is drawn").
    function at(metres) { return { phase: "guiding", fix: "valid", latitude: 59.915 + metres / 111320, longitude: 10.74, heading: 0 } }
    function driven() {
        const map = createTemporaryObject(maps, test, { style: pane.map.style, state: at(0), route: [[59.915, 10.74], [59.925, 10.74]] })
        tryCompare(map.canvas, "loaded", true, 10000)
        map.zoomBy(17 - map.level)
        tryCompare(map.canvas, "zoom", 17); tryCompare(map.canvas, "moving", false, 3000)
        let last = -1
        tryVerify(() => { const same = last === map.canvas.drawn; last = map.canvas.drawn; wait(300); return same }, 10000, "it is never at rest")
        return map
    }
    function test_a_car_that_stands_is_not_drawn_again() {
        const map = driven(), before = map.canvas.drawn
        for (let i = 0; i < 10; ++i) { map.state = Object.assign(at(0), { remaining_s: i }); wait(100) }   // the same place, told again
        compare(map.canvas.drawn - before, 0)
        verify(!map.canvas.moving)
    }
    function test_a_drive_is_drawn_thirty_times_a_second_at_most() {
        const map = driven(), before = map.canvas.drawn, begun = Date.now()
        for (let i = 1; i <= 10; ++i) { map.state = at(4 * i); wait(200) }        // 20 m/s, five places a second: 90 pixels a second
        const drawn = map.canvas.drawn - before, seconds = (Date.now() - begun) / 1000
        verify(drawn <= 30 * seconds + 2, drawn + " pictures in " + seconds + " s")
        verify(drawn >= 10 * seconds, drawn + " pictures in " + seconds + " s: that is no even movement")
    }
    function test_a_slow_car_is_drawn_when_it_is_seen_to_move() {
        const map = driven(), before = map.canvas.drawn
        for (let i = 1; i <= 10; ++i) { map.state = at(0.05 * i); wait(200) }     // half a metre in all: 2.4 pixels
        const drawn = map.canvas.drawn - before
        verify(drawn >= 3 && drawn <= 10, drawn + " pictures")
    }
    // Not the map alone: an animation of anything here has the whole screen drawn at its every beat. Near a turn the card's colour changes too.
    property int shown: 0
    Connections { target: test.Window.window; function onFrameSwapped() { ++test.shown } }
    function test_a_drive_is_not_shown_at_every_beat() {
        drive.metres = 100
        settled()
        const begun = Date.now(), before = shown
        drive.running = true
        wait(2000)
        drive.running = false
        const pictures = shown - before, seconds = (Date.now() - begun) / 1000
        verify(pictures <= 30 * seconds + 6, pictures + " pictures of the screen in " + seconds + " s")
        verify(pictures >= 5 * seconds, pictures + " pictures of the screen in " + seconds + " s")
    }
    // A hand took the map away: the vehicle moves over a map that stands.
    function test_a_map_that_does_not_follow_is_not_drawn() {
        const map = driven()
        map.canvas.drag(Qt.point(80, 0))
        wait(500)
        const before = map.canvas.drawn, y = map.canvas.vehicle.y
        for (let i = 1; i <= 5; ++i) { map.state = at(4 * i); wait(200) }
        tryVerify(() => map.canvas.vehicle.y < y - 40, 3000, "the vehicle went on")
        compare(map.canvas.drawn - before, 0)
    }
    function test_nothing_is_asked_of_the_network() { 
        drive.metres = 2000
        tryCompare(pane.map.canvas, "moving", false, 3000)
        compare(bench.held(), asked)
    }
}
