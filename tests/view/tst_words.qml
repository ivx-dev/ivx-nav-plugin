import QtQuick
import QtTest
import Navigation.View

TestCase {
    name: "Card"
    Line { id: card; width: 440; state: ({}) }
    Manoeuvre { id: turn; width: 380; state: ({}) }
    Arrival { id: arrival; state: ({}) }
    function text(name) { return findChild(card, name).text }
    function show(m, extra) {
        card.state = Object.assign({ phase: "guiding", fix: "valid", destination: "Old Library", remaining_s: 240, remaining_m: 3300,
                                     next: { turn: "left", road: "Hill Road", in_m: m } }, extra || {})
        turn.state = card.state; arrival.state = card.state
    }
    function test_distances_data() {
        return [{ m: 4, is: "0 m" }, { m: 52, is: "50 m" }, { m: 159, is: "150 m" }, { m: 160, is: "0.2 km" }, { m: 1000, is: "1.0 km" },
                { m: 12400, is: "12.4 km" }, { m: undefined, is: "–" }]
    }
    function test_distances(row) { show(row.m); compare(text("distance"), row.is); compare(findChild(turn, "distance").text, row.is) }
    function test_time_left_data() { return [{ s: 5, is: "1 min" }, { s: 3540, is: "59 min" }, { s: 3600, is: "1 h" }, { s: 12000, is: "3 h 20 min" }, { s: undefined, is: "–" }] }
    function test_time_left(row) { show(90, { remaining_s: row.s }); compare(findChild(arrival, "left").text, row.is + " · 3.3 km") }
    function test_lost() {
        show(200, { fix: "expired" })
        compare(text("distance"), "No position")       // and not the last distance
        compare(findChild(turn, "distance").text, "No position")
    }
    function test_there() {
        show(0, { phase: "arrived", next: undefined })
        compare(text("road"), "You have arrived: Old Library")
        compare(text("distance"), "")
        verify(!turn.visible)
        compare(findChild(arrival, "eta").text, "You have arrived")
    }
    function test_nothing() { card.state = { phase: "browsing", fix: "none" }; compare(text("road"), "No destination") }
}
