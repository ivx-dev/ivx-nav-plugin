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
