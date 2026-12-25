import QtQuick
import QtTest
import NavigationView

TestCase {
    name: "Card"
    Card { id: card; width: 440; state: ({}) }
    function text(name) { return findChild(card, name).text }
    function show(m, extra) {
        card.state = Object.assign({ phase: "guiding", fix: "valid", destination: "Old Library", remaining_s: 240,
                                     next: { turn: "left", road: "Hill Road", in_m: m } }, extra || {})
    }
    function test_distances_data() {
        return [{ m: 4, is: "10 m" }, { m: 52, is: "50 m" }, { m: 94, is: "90 m" }, { m: 96, is: "100 m" }, { m: 430, is: "450 m" },
                { m: 994, is: "1000 m" }, { m: 1000, is: "1.0 km" }, { m: 9949, is: "9.9 km" }, { m: 12400, is: "12 km" }, { m: undefined, is: "–" }]
    }
    function test_distances(row) { show(row.m); compare(text("distance"), row.is) }
    function test_lost() {
        show(200, { fix: "expired" })
        compare(text("distance"), "No position")       // and not the last distance
    }
    function test_there() {
        show(0, { phase: "arrived", next: undefined })
        compare(text("road"), "You are there: Old Library")
        compare(text("distance"), "")
    }
    function test_nothing() { card.state = { phase: "browsing", fix: "none" }; compare(text("road"), "No destination") }
}
