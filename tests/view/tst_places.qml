import QtQuick
import QtTest
import Navigation.View

// The screen at the sizes of the shell's places: nothing lies on anything else, the shell's corners stay free, and the
// credit the map's licences require is there.
TestCase {
    id: test
    name: "Places"
    when: windowShown
    width: 1280; height: 400
    visible: true
    property var last: null
    readonly property var guiding: ({ phase: "guiding", fix: "valid", latitude: 59.91, longitude: 10.74, heading: 0, destination: "The Very Long Name of an Old Library",
                                      remaining_s: 35000, remaining_m: 1234000, next: { turn: "left", road: "A Street with a Long Name Indeed", in_m: 300 },
                                      then: { turn: "right", road: "Another Street with a Long Name", in_m: 900 } })
    Place { id: panel; state: test.guiding; style: ""; onAsked: (what, value) => test.last = [what, value] }

    function sizes() { return [[455, 400, true], [640, 400, true], [910, 400, true], [910, 350, true], [1280, 400, true], [1280, 350, true], [439, 326, false], [894, 326, false]].map(s => ({ tag: s[0] + "x" + s[1], w: s[0], h: s[1], pane: s[2] })) }
    function lay(row, state) {
        panel.width = row.w; panel.height = row.h; panel.corner = row.pane ? Qt.size(100, 60) : Qt.size(0, 0)
        panel.search.opened = false; panel.style = ""; panel.state = state
    }
    function box(item) { const p = item.mapToItem(panel, 0, 0); return Qt.rect(Math.min(p.x, item.mapToItem(panel, item.width, item.height).x), Math.min(p.y, item.mapToItem(panel, item.width, item.height).y), item.width, item.height) }
    function apart(a, b) { return a.x >= b.x + b.width || b.x >= a.x + a.width || a.y >= b.y + b.height || b.y >= a.y + a.height }
    function free(items, row) {
        const boxes = items.map(n => ({ n: n, i: findChild(panel, n) })).filter(o => o.i.visible).map(o => ({ n: o.n, b: box(o.i) }))
        if (row.pane) boxes.push({ n: "left corner", b: Qt.rect(0, 0, 100, 60) }, { n: "right corner", b: Qt.rect(row.w - 100, 0, 100, 60) })
        for (let i = 0; i < boxes.length; ++i) {
            const b = boxes[i].b
            verify(b.x >= 0 && b.y >= 0 && b.x + b.width <= row.w && b.y + b.height <= row.h, boxes[i].n + " is inside")
            for (let k = 0; k < i; ++k) verify(apart(b, boxes[k].b), boxes[i].n + " and " + boxes[k].n)
        }
        return boxes.length
    }
    function test_guiding_data() { return sizes() }
    function test_guiding(row) {
        lay(row, guiding)
        compare(panel.map === null, row.w < 700)          // a third of the screen: turn by turn, and no map lives
        tryVerify(() => (findChild(panel, "credit") === null) === (row.w < 700))
        const names = row.w < 700 ? ["manoeuvre", "arrival", "search"] : ["manoeuvre", "arrival", "search", "closer", "farther", "up", "view", "recenter"]
        compare(free(names, row), names.length + (row.pane ? 2 : 0))
        verify(findChild(panel, "then").visible)
        verify(!findChild(panel, "distance").truncated)
        if (row.w >= 700) for (const n of names) verify(apart(box(findChild(panel, n)), Qt.rect(row.w / 2 - 14, row.h * panel.map.anchor.y - 14, 28, 28)), "the vehicle is not covered by " + n)
    }
    function test_credit_data() { return sizes().filter(s => s.w >= 700) }
    function test_credit(row) {
        lay(row, guiding)
        panel.style = "file:///nothing/style.json"
        const credit = findChild(panel, "credit")
        verify(credit.visible)
        for (const name of ["OpenMapTiles", "OpenStreetMap contributors"]) verify(credit.text.indexOf("© " + name) >= 0)
        verify(free(["credit", "arrival", "recenter"], row) >= 3)
    }
    function test_simple_says_data() {
        return [{ tag: "no maps", state: { phase: "browsing", fix: "valid", maps: false }, say: "No maps installed", where: "" },
                { tag: "there", state: { phase: "arrived", fix: "valid", destination: "Old Library" }, say: "You have arrived", where: "Old Library" }]
    }
    function test_simple_says(row) {
        for (const size of sizes().filter(s => s.w < 700)) {
            lay(size, row.state)
            compare(findChild(panel, "say").text, row.say); compare(findChild(panel, "where").text, row.where)
            free(["idle", "search"], size)
            verify(!findChild(panel, "manoeuvre").visible)
        }
    }
    // Nobody is guided: the map, in a third of the screen too, with what there is to say under the search.
    function test_narrow_map_data() {
        return [{ tag: "nothing", state: { phase: "browsing", fix: "valid" }, say: "" },
                { tag: "no position", state: { phase: "browsing", fix: "none" }, say: "No position" },
                { tag: "no route", state: { phase: "browsing", fix: "valid", problem: "no_route", destination: "Old Library" }, say: "No route found" }]
    }
    function test_narrow_map(row) {
        for (const size of sizes().filter(s => s.w < 700).concat([{ w: 455, h: 350, pane: true }])) {
            lay(size, row.state)
            verify(panel.map !== null)
            tryVerify(() => findChild(panel, "idle") === null)      // the other face is gone a moment later
            panel.style = "file:///nothing/style.json"
            compare(findChild(panel, "say").text, row.say); compare(findChild(panel, "say").visible, row.say !== "")
            free(["search", "say", "closer", "farther", "up", "view", "recenter", "credit"], size)
        }
        panel.state = guiding          // a drive: turn by turn, as before
        verify(panel.map === null && findChild(panel, "manoeuvre").visible)
    }
    function test_simple_lost() {
        lay(sizes()[0], Object.assign({}, guiding, { fix: "expired" }))
        compare(findChild(panel, "distance").text, "No position")
        verify(!findChild(panel, "distance").truncated)
    }
    function test_search_data() { return sizes() }
    function test_search(row) {
        lay(row, Object.assign({}, guiding, { phase: "browsing", parked: true }))
        panel.search.open()
        if (row.w >= 500) verify(free(["cancel", "results"], row) >= 2)
        verify(findChild(panel, "query").width >= 150 && !findChild(panel, "hint").truncated, "the field has room for a name")
        compare(findChild(panel, "keyboard").visible, row.w >= 880)
    }
    function test_no_map() {
        lay(sizes()[2], guiding)
        verify(findChild(panel, "fault").visible)
        compare(findChild(panel, "fault").text, "No map installed")
        verify(!findChild(panel, "credit").visible)
    }
    // Typing only where the car is known to stand: moving, or nobody says, there is no keyboard.
    function test_typing_data() { return [{ tag: "parked", parked: true, may: true }, { tag: "driving", parked: false, may: false }, { tag: "not known", parked: undefined, may: false }] }
    function test_typing(row) {
        lay(sizes()[2], Object.assign({}, guiding, { phase: "browsing", parked: row.parked }))
        panel.search.open()
        compare(findChild(panel, "keyboard").visible, row.may)
        compare(findChild(panel, "locked").visible, !row.may)
    }
    function test_end() {
        lay(sizes()[0], guiding)
        mouseClick(findChild(panel, "end"))
        compare(last, ["stop", null])
    }
}
