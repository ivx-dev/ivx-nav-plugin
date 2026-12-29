import QtQuick
import QtTest
import Navigation.View

// A destination found, looked at and driven to, with a finger; the stand-in presenter answers.
TestCase {
    id: test
    name: "Search"
    when: windowShown
    width: 910; height: 400
    visible: true
    property var drive: bench.drive()
    property var said: []
    Place { corner: Qt.size(100, 60); id: pane; width: 910; height: 400; state: test.drive.state; route: test.drive.route; style: ""; onAsked: (what, value) => { test.said.push(what); test.drive.ask(what, value) } }
    function find(name) { return findChild(pane, name) }
    function init() { drive.running = false; drive.ask("search", ""); drive.ask("stop", null); pane.search.opened = false; said = [] }

    function test_found_and_started() {
        compare(drive.route.length, 0)
        mouseClick(find("search"))
        verify(pane.search.opened)
        pane.search.type("old")
        compare(find("results").count, 1)
        mouseClick(find("results").itemAtIndex(0))
        compare(drive.state.phase, "preview")          // a route to look at guides nobody
        verify(!find("manoeuvre").visible)
        verify(drive.route.length > 1)
        compare(find("place").text, "Old Library")
        mouseClick(find("start"))
        compare(drive.state.phase, "guiding")
        verify(!pane.search.opened)
        compare(said, ["search", "preview", "start"])
    }
    function keys(text) { for (const c of text) keyClick(c) }
    // A real keyboard, beside the keys on the screen and where there are none.
    function test_typed_data() { return [{ tag: "wide", w: 910, h: 350 }, { tag: "narrow", w: 455, h: 350 }] }
    function test_typed(row) {
        pane.width = row.w; pane.height = row.h
        mouseClick(find("search"))
        verify(find("query").activeFocus)
        keys("oldx"); keyClick(Qt.Key_Backspace)
        compare(pane.search.query, "old"); compare(find("query").text, "old")
        compare(find("results").count, 1)
        keyClick(Qt.Key_Return)
        compare(drive.state.phase, "preview")
        compare(find("place").text, "Old Library")
        verify(!find("query").activeFocus)
        const arrive = find("arrive"), start = find("start")
        verify(arrive.mapToItem(pane, 0, arrive.height).y <= start.mapToItem(pane, 0, 0).y, "Start does not cover the time")
        mouseClick(find("cancel")); mouseClick(find("cancel"))
        verify(!pane.search.opened)
        pane.width = 910; pane.height = 400
    }
    // A route is looked at, and somebody types: it is dropped, and every letter arrives though the state comes anew.
    function test_typed_over_a_preview() {
        mouseClick(find("search")); pane.search.type("old"); drive.ask("preview", "library")
        verify(pane.search.looks)
        pane.search.query = ""
        mouseClick(find("query")); verify(find("query").activeFocus)
        pane.state = Object.assign({}, drive.state, { offer: Object.assign({}, drive.state.offer) })
        verify(find("query").activeFocus)
        pane.state = Qt.binding(() => test.drive.state)
        keys("old")
        compare(pane.search.query, "old")
        verify(!pane.search.looks && find("results").visible && find("results").count === 1)
    }
    function test_typed_and_tapped() {
        mouseClick(find("search"))
        keys("ol")
        find("keyboard").key("d")
        compare(find("query").text, "old")
        keyClick(Qt.Key_Escape)
        verify(!pane.search.opened)
    }
    function test_no_keys_while_driving() {
        const all = drive
        pane.state = Qt.binding(() => Object.assign({}, all.state, { parked: false }))
        mouseClick(find("search"))
        mouseClick(find("query")); keys("old")
        compare(pane.search.query, "")
        pane.state = Qt.binding(() => all.state)
    }
    // The search lies over the map: a tap on a place found is no tap on the button under it, nor one on the field a tap on "Where to?", which begins anew.
    function test_nothing_under_it_is_pressed() {
        const view = find("view"), at = view.mapToItem(pane, 28, 28)
        mouseClick(pane, at.x, at.y); verify(pane.map.kept.threeD)          // it is there, and takes a tap
        pane.map.kept.threeD = false
        pane.width = 640
        const under = find("view").mapToItem(pane, 28, 28)
        mouseClick(find("search")); pane.search.type("old")
        const field = find("query").parent
        mouseClick(field, 30, 28); compare(pane.search.query, "old")
        const one = find("results").itemAtIndex(0), top = one.mapToItem(pane, 0, 0).y
        verify(find("results").count === 1)
        pane.height = pane.height + top + one.height / 2 - under.y           // the button comes to lie under it
        waitForRendering(pane)
        const now = find("view").mapToItem(pane, 28, 28)
        verify(one.contains(pane.mapToItem(one, now.x, now.y)))
        mouseClick(pane, now.x, now.y)
        verify(said.includes("preview")); verify(!pane.map.kept.threeD)
        pane.width = 910; pane.height = 400
    }
    function test_nothing_found() {
        mouseClick(find("search"))
        pane.search.type("qqq")
        compare(find("results").count, 0)
        verify(find("nothing").visible)
        compare(find("nothing").text, "No places match")
    }
    function test_back_from_the_preview() {
        pane.search.open(); pane.search.type("old")
        drive.ask("preview", "library")
        mouseClick(find("cancel"))
        compare(drive.state.phase, "browsing")
        verify(pane.search.opened)
        mouseClick(find("cancel"))
        verify(!pane.search.opened)
    }
}
