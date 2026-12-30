import QtQuick
import QtTest
import Navigation.View
import "../../qml/Guide.js" as Guide

// The panel of the maps by region: what it says of each, and what a finger on it asks. Regions are invented.
TestCase {
    id: test
    name: "Maps"
    when: windowShown
    width: 910; height: 400
    visible: true

    component Model: QtObject {
        property bool available: true
        property string mode: "night"
        property bool typing: true                   // the car stands: a field may be written in
        property var state: ({ phase: "browsing", fix: "none", maps: false, maps_change: 1 })
        property var calls: []
        function call(operation, args, answer) { calls.push([operation, args, answer]); return true }
    }
    component Shell: Model {                         // that of a full page (ivx-hmi ivi-core/NodeModel.h)
        property string view: ""
        property var views: []
        function askView(id) { views.push(id); view = id }
    }
    Component { id: models; Model {} }
    Component { id: shells; Shell {} }
    Component { id: lists; Maps { width: 894; height: 326 } }
    Component { id: panes; Pane { width: 910; height: 400 } }
    Component { id: panels; Panel { width: 894; height: 326 } }
    SignalSpy { id: asked; signalName: "asked" }

    function map(region, is, more) {
        return Object.assign({ region: region, name: region[0].toUpperCase() + region.slice(1), version: "2026-12-24", is: is, size_mb: 640, percent: 0, shown: false, chosen: false,
                               newer: "", attribution: "© OpenMapTiles © OpenStreetMap contributors" }, more || {})
    }
    function shows(maps, more) {
        const list = createTemporaryObject(lists, test, { maps: Object.assign({ maps: maps, looking: false, listed: true, problem: "", problem_region: "", needs_mb: 0, has_mb: 0 }, more || {}) })
        asked.target = list; asked.clear()
        waitForRendering(list)
        return list
    }
    function row(list, name) { const one = findChild(list, "map." + name); verify(one, name); return one }
    function open(list, name) { return ["load", "stop", "choose", "remove", "keep", "yes"].filter(b => findChild(row(list, name), b).visible).join(" ") }
    function press(list, name, button) { mouseClick(findChild(row(list, name), button)); waitForRendering(list, 200) }
    function last() { const a = asked.signalArguments[asked.count - 1]; return [a[0], a[1]] }

    function test_what_is_said_data() {
        return [
            { tag: "offered", m: map("town", "offered"), says: "Not on the car · 24 Dec 2026 · 640 MB", open: "load" },
            { tag: "here", m: map("town", "here", { size_mb: 970, shown: true, chosen: true }), says: "On the car · 24 Dec 2026 · 970 MB", open: "remove" },
            { tag: "another is used", m: map("town", "here", { size_mb: 1200 }), says: "On the car · 24 Dec 2026 · 1.2 GB", open: "choose remove" },
            { tag: "newer", m: map("town", "here", { newer: "2027-02-01", chosen: true }), says: "On the car · 24 Dec 2026 · 640 MB · newer: 1 Feb 2027", open: "load remove" },
            { tag: "disk", m: map("town", "disk", { shown: true }), says: "On the car's map disk · 24 Dec 2026 · 640 MB", open: "" },
            { tag: "loading", m: map("town", "loading", { percent: 37 }), says: "Loading · 37%", open: "stop" },
            { tag: "checking", m: map("town", "checking", { percent: 100 }), says: "Checking what came", open: "stop" },
            { tag: "stopped", m: map("town", "stopped", { percent: 37 }), says: "Stopped at 37%", open: "load remove" },
            { tag: "its search is newer", m: map("town", "disk", { search: "2026-12-28", shown: true }), says: "On the car's map disk · 24 Dec 2026 · 640 MB · house numbers: 28 Dec 2026", open: "" },
            { tag: "a search alone", m: map("town", "offered", { part: true, version: "2026-12-28", size_mb: 13 }), says: "28 Dec 2026 · 13 MB", open: "load", title: "House numbers for Town", button: "Update" },
            { tag: "a search is stopped", m: map("town", "stopped", { part: true, percent: 37 }), says: "Stopped at 37%", open: "load remove", title: "House numbers for Town", button: "Go on" },
            { tag: "a day of another form", m: map("town", "offered", { version: "1" }), says: "Not on the car · 1 · 640 MB", open: "load" }]
    }
    function test_what_is_said(data) {
        const list = shows([data.m]), name = data.m.is === "disk" ? "town.disk" : data.m.part ? "town.search" : "town"
        if (data.title) { compare(findChild(row(list, name), "title").text, data.title); compare(findChild(row(list, name), "load").text, data.button) }
        compare(findChild(row(list, name), "says").text, data.says)
        compare(open(list, name), data.open)
        compare(findChild(list, "mapsCredit").text, "© OpenMapTiles © OpenStreetMap contributors")
    }
    function test_why_not_data() {
        return [
            { tag: "no room", more: { problem: "no_room", problem_region: "town", needs_mb: 1994, has_mb: 850 }, says: "Town: No room: needs 2.0 GB, has 850 MB" },
            { tag: "not reached", more: { problem: "not_reached" }, says: "The map server is not reached" },
            { tag: "software", more: { problem: "no_folder" }, says: "The car's software must be updated first" },
            { tag: "broken", more: { problem: "broken", problem_region: "town" }, says: "Town: The map came broken. It was thrown away" },
            { tag: "a broken search", more: { problem: "broken", problem_region: "town", problem_part: true }, says: "House numbers for Town: What came is broken. It was thrown away" },
            { tag: "guiding", more: { problem: "guiding", problem_region: "town" }, says: "Town: Not while the map guides" },
            { tag: "none", more: {}, says: "" }]
    }
    function test_why_not(data) {
        const list = shows([map("town", "offered")], data.more), line = findChild(list, "mapsProblem")
        compare(line.text, data.says); compare(line.visible, data.says !== "")
        verify(findChild(list, "mapsList").y >= (line.visible ? line.y + line.height : line.y))     // and nothing lies over it
        compare(findChild(list, "look").open, data.more.problem !== "no_folder")
    }
    function test_every_word_has_its_line() {
        for (const p of ["no_folder", "no_server", "not_reached", "refused", "ended", "no_room", "broken", "not_there", "not_written", "guiding", "no_fit"]) verify(Guide.mapsProblem({ problem: p }), p)
        compare(Guide.mapsProblem({ problem: "" }), "")
    }
    function test_wishes() {
        const list = shows([map("town", "here", { chosen: true, shown: true }), map("village", "here"), map("coast", "offered"), map("hills", "stopped", { percent: 5 })])
        compare(asked.count, 0)                      // nothing before a finger
        mouseClick(findChild(list, "look")); compare(last(), ["maps_look", null])
        press(list, "village", "choose"); compare(last(), ["map_choose", "village"])
        press(list, "coast", "load"); compare(last(), ["map_load", "coast"])
        compare(asked.count, 3)
    }
    // A map and its search alone have one region: a press is of the one that it is on.
    function test_a_search_alone() {
        const list = shows([map("town", "here", { newer: "2027-02-01", chosen: true }), map("town", "stopped", { part: true, percent: 5 })])
        press(list, "town.search", "load"); compare(last(), ["map_load", { region: "town", part: true }])
        press(list, "town", "load"); compare(last(), ["map_load", "town"])
        press(list, "town.search", "remove"); compare(open(list, "town.search"), "keep yes"); compare(open(list, "town"), "load remove")
        compare(findChild(row(list, "town.search"), "says").text, "Throw away what came?")
        press(list, "town.search", "yes"); compare(last(), ["map_remove", { region: "town", part: true }])
        // and as it goes out of the page
        const model = createTemporaryObject(models, test), pane = createTemporaryObject(panes, test, { model: model })
        waitForRendering(pane); mouseClick(findChild(pane, "openMaps"))
        model.calls.filter(c => c[0] === "maps")[0][2](true, { done: true, maps: { maps: [map("town", "offered", { part: true })], problem: "" } })
        const its = findChild(pane, "mapsPanel").item
        waitForRendering(its); press(its, "town.search", "load")
        const load = model.calls[model.calls.length - 1]
        compare(load[0], "map_load"); compare(load[1], { region: "town", part: true })
    }
    function test_one_at_a_time() {
        const list = shows([map("town", "loading", { percent: 3 }), map("coast", "offered")])
        press(list, "coast", "load"); mouseClick(findChild(list, "look")); compare(asked.count, 0)
        press(list, "town", "stop"); compare(last(), ["map_stop", null])
    }
    function test_removing_is_asked_once() {
        const list = shows([map("town", "here", { shown: true, chosen: true }), map("village", "here", { chosen: true })])
        press(list, "town", "remove")
        compare(asked.count, 0); compare(open(list, "town"), "keep yes"); compare(open(list, "village"), "remove")
        compare(findChild(row(list, "town"), "says").text, "Remove it from the car?")
        const one = row(list, "town"), keep = findChild(one, "keep").mapToItem(one, 0, 0).x, yes = findChild(one, "yes").mapToItem(one, 0, 0).x
        verify(yes < keep)                           // a second tap in the same place removes nothing
        press(list, "town", "keep"); compare(asked.count, 0); compare(open(list, "town"), "remove")
        press(list, "town", "remove"); press(list, "town", "yes")
        compare(last(), ["map_remove", "town"]); compare(asked.count, 1)
    }
    function test_none() {
        const list = shows([], { listed: false })
        compare(findChild(list, "mapsEmpty").text, "No map on the car"); verify(findChild(list, "look").strong); verify(!findChild(list, "mapsCredit").visible)
    }
    function test_narrow() {                         // the pane beside Nina: nothing is under another
        const list = createTemporaryObject(lists, test, { width: 440, maps: { maps: [map("town", "here", { newer: "2027-02-01" })], problem: "" } })
        waitForRendering(list)
        const one = row(list, "town"), says = findChild(one, "says"), load = findChild(one, "load")
        verify(says.mapToItem(one, 0, says.height).y <= load.mapToItem(one, 0, 0).y)
        verify(load.mapToItem(one, 0, 0).x >= 0)
    }

    // Without a map the page says so, and leads there: by the shell's own menu, or over the map where the shell has none (an older one).
    function test_from_the_pane() {
        const model = createTemporaryObject(models, test), pane = createTemporaryObject(panes, test, { model: model })
        waitForRendering(pane)
        verify(!model.calls.some(c => c[0].startsWith("map")))
        mouseClick(findChild(pane, "openMaps"))
        verify(pane.place.mapsShown)
        const ask = model.calls.filter(c => c[0] === "maps")
        compare(ask.length, 1)
        ask[0][2](true, { done: true, maps: { maps: [map("town", "offered")], problem: "" } })
        const list = findChild(pane, "mapsPanel").item
        waitForRendering(list)
        press(list, "town", "load")
        const load = model.calls[model.calls.length - 1]
        compare(load[0], "map_load"); compare(load[1].region, "town")
        load[2](true, { done: true, maps: { maps: [map("town", "loading", { percent: 1 })], problem: "" } })
        compare(findChild(row(list, "town"), "says").text, "Loading · 1%")
        model.state = Object.assign({}, model.state, { maps_change: 2 })                          // each change is read once
        model.state = Object.assign({}, model.state, { fix: "valid" })
        compare(model.calls.filter(c => c[0] === "maps").length, 2)
        mouseClick(findChild(list, "mapsBack"))
        verify(!pane.place.mapsShown)
        model.state = Object.assign({}, model.state, { maps_change: 3 })
        compare(model.calls.filter(c => c[0] === "maps").length, 2)                                // closed: nobody reads it
    }
    // A press on the panel is the panel's alone: "Look for maps" lies over "Where to?", which took the tap too, opened the search out of
    // sight, and its field brought the keyboard.
    function test_nothing_under_it_is_pressed_data() {
        const all = []
        for (const how of ["mouse", "touch"]) for (const w of [894, 640, 439]) all.push({ tag: how + " " + w, how: how, w: w })
        return all
    }
    function test_nothing_under_it_is_pressed(row_) {
        const model = createTemporaryObject(shells, test), panel = createTemporaryObject(panels, test, { model: model, width: row_.w })
        model.state = Object.assign({}, model.state, { maps: "/nowhere" })                         // a map is there: the page has it at every width
        const place = panel.place, field = findChild(panel, "query")
        waitForRendering(panel)
        const pill = findChild(panel, "search"), under = pill.mapToItem(panel, pill.width / 2, pill.height / 2)
        tap(panel, under.x, under.y, row_.how); verify(place.search.opened); place.search.close()   // the pill is there, and takes a tap
        verify(!field.activeFocus)
        model.view = "maps"
        model.calls.find(c => c[0] === "maps")[2](true, { done: true, maps: { maps: [map("town", "offered")], problem: "" } })
        const list = findChild(panel, "mapsPanel").item, look = findChild(list, "look")
        waitForRendering(list)
        const at = look.mapToItem(panel, look.width / 2, look.height / 2)
        tap(panel, at.x, at.y, row_.how)
        verify(model.calls.some(c => c[0] === "maps_look"))
        verify(!place.search.opened); verify(!field.activeFocus)
        for (let x = 10; x < panel.width; x += 40) for (let y = 70; y < panel.height; y += 40) tap(panel, x, y, row_.how)    // nor anywhere else
        verify(!place.search.opened); verify(!field.activeFocus); verify(!place.map.kept.threeD && !place.map.kept.headingUp)
    }
    function tap(item, x, y, how) {
        if (how === "mouse") return mouseClick(item, x, y)
        const touch = touchEvent(item)
        touch.press(0, item, x, y).commit(); touch.release(0, item, x, y).commit()
    }
    // Typed in, then the maps are opened by the shell's menu: the field is left, and is not taken up again when they close.
    function test_the_field_is_left() {
        const model = createTemporaryObject(shells, test), panel = createTemporaryObject(panels, test, { model: model })
        waitForRendering(panel)
        panel.place.search.open()
        verify(findChild(panel, "query").activeFocus)
        model.view = "maps"
        verify(!findChild(panel, "query").activeFocus)
        model.view = ""
        verify(!findChild(panel, "query").activeFocus)
    }
    // In the left pane too, at each of its widths, and with a map on the car: "Maps" in the menu lit up there and nothing opened.
    function test_from_the_menu_in_the_pane_data() { return [{ tag: "455", w: 455 }, { tag: "910", w: 910 }, { tag: "1280", w: 1280 }] }
    function test_from_the_menu_in_the_pane(row_) {
        const model = createTemporaryObject(shells, test), pane = createTemporaryObject(panes, test, { model: model, width: row_.w })
        model.state = Object.assign({}, model.state, { maps: "/nowhere" })
        waitForRendering(pane)
        model.view = "maps"
        verify(pane.place.mapsShown); verify(!pane.place.uncovered)
        const ask = model.calls.filter(c => c[0] === "maps")
        compare(ask.length, 1)
        ask[0][2](true, { done: true, maps: { maps: [map("town", "here")], problem: "" } })
        verify(row(findChild(pane, "mapsPanel").item, "town")); verify(!findChild(pane, "mapsBack").visible)
        model.view = ""
        verify(!pane.place.mapsShown); verify(pane.place.uncovered)
    }
    function test_from_the_full_page() {
        const model = createTemporaryObject(shells, test), panel = createTemporaryObject(panels, test, { model: model })
        waitForRendering(panel)
        mouseClick(findChild(panel, "openMaps"))
        compare(model.views, ["maps"]); verify(panel.place.mapsShown); verify(!findChild(panel, "mapsBack").visible)
        model.view = ""
        verify(!panel.place.mapsShown)
    }
}
