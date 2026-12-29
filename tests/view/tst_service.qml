import QtQuick
import QtTest
import Navigation.View

// The faces as IVI Core makes them, with its `model` (ivx-hmi ivi-core/NodeModel.h): what they ask the presenter, and when.
TestCase {
    id: test
    name: "Service"
    when: windowShown
    width: 910; height: 400
    visible: true

    component Model: QtObject {
        property bool available: true
        property bool typing: false
        property string mode: "night"
        property var state: ({})
        property var calls: []                       // [operation, arguments, answer]
        property bool full: false                    // 8 calls under way: no more is taken
        property var scheme: ({})                    // IVI Core's colours of the mode (ivi-core/Scheme.h); none: an older one
        function call(operation, args, answer) {
            if (full) return false
            calls.push([operation, args, answer])
            return true
        }
    }
    Component { id: models; Model {} }
    Component { id: panes; Pane { width: 910; height: 400 } }
    Component { id: panels; Panel { width: 894; height: 326 } }
    Component { id: cards; Card { width: 400 } }
    function made(what, state) {
        const model = createTemporaryObject(models, test, { state: state || {} })
        return createTemporaryObject(what, test, { model: model })
    }
    readonly property var guiding: ({ phase: "guiding", fix: "valid", latitude: 59.9, longitude: 10.7, heading: 90, way: 3, destination: "Old Library",
                                      remaining_m: 900, remaining_s: 120, next: { turn: "left", road: "Hill Road", in_m: 300 } })

    // On Home the card draws in the System UI's colours, day or night (IVX-HMI-DAY); without them, in the navigation's own.
    function test_card_on_home_follows_day_and_night() {
        const night = { mode: "night", bg: "#002b36", surface: "#073642", line: "#073642", text: "#93a1a1", muted: "#839496" }
        const day = { mode: "day", bg: "#fdf6e3", surface: "#eee8d5", line: "#eee8d5", text: "#073642", muted: "#586e75" }
        const card = made(cards, { phase: "browsing", fix: "valid" })
        const frame = card.frame, line = card.line
        compare(String(frame.color), String(Theme.bg))                      // no scheme: the navigation's own
        card.model.scheme = night
        compare(String(frame.color), night.bg); compare(String(frame.border.color), night.line)
        compare(String(line.ground), night.surface); compare(String(line.second), night.muted)
        card.model.scheme = day
        compare(String(frame.color), day.bg); compare(String(frame.border.color), day.line)
        compare(String(line.ground), day.surface); compare(String(line.words), day.text); compare(String(line.second), day.muted)
    }
    // The map's style is that of IVI Core's mode, in every face that has a map; none said (an older one): the night.
    function test_map_follows_day_and_night() {
        const at = "file:///data/maps/current/share/styles"
        for (const what of [panes, panels]) {
            const face = made(what, { phase: "browsing", fix: "none", styles: at })
            const map = findChild(face, "canvas")
            compare(map.style, at + "/night/style.json")
            face.model.mode = "day"
            compare(map.style, at + "/3d/style.json"); compare(findChild(face, "canvas"), map)
            face.model.mode = "night"
            compare(map.style, at + "/night/style.json")
            face.model.mode = ""
            compare(map.style, at + "/night/style.json")
            face.model.state = { phase: "browsing", fix: "none" }
            compare(map.style, "")                          // no maps
        }
    }
    // Godwit's own colours follow IVI Core's mode too, with the map, in the full view and the pane, changed while they are open; none
    // said (an older one): the night. Theme is one: two faces alive at once have the one mode.
    function test_own_colours_follow_day_and_night() {
        const night = { card: "#1a1a1a", tx: "#ffffff", tx2: "#aaaaaa", way: "#52a441" }
        const day = { card: "#ffffff", tx: "#1a1a1a", tx2: "#4a4a4a", way: "#3d7b31" }
        const at = "file:///data/maps/current/share/styles"
        const faces = [made(panes, Object.assign({ styles: at }, guiding)), made(panels, Object.assign({ styles: at }, guiding))]
        const seen = (face, want, style) => {
            const map = findChild(face, "canvas"), pill = findChild(face, "search"), road = findChild(findChild(face, "manoeuvre"), "road")
            verify(map && pill && road)
            compare(map.style, at + style + "/style.json")
            compare(String(pill.color), want.card); compare(String(road.color), want.tx2)
            compare(String(map.line), want.way)
            const dot = findChild(face, "vehicle").children
            compare(String(dot[0].color), want.way); compare(String(dot[2].color), want.way)
        }
        for (const face of faces) seen(face, night, "/night")
        for (const face of faces) face.model.mode = "day"
        verify(!Theme.dark)
        for (const face of faces) seen(face, day, "/3d")
        for (const face of faces) face.model.mode = "night"
        for (const face of faces) seen(face, night, "/night")
        for (const face of faces) face.model.mode = ""
        for (const face of faces) seen(face, night, "/night")
        faces[0].model.mode = faces[1].model.mode = "day"
        faces[0].destroy()                                  // one face goes: the other is as it was
        wait(0)
        seen(faces[1], day, "/3d")
        faces[1].model.mode = "night"
        verify(Theme.dark)
    }
    // Readable by day and by night: words 4.5 to 1 over what they lie on; the way's green and the alert 3 to 1 over the map's light
    // ground by day (#f5f5f5 to white: the day style's ground lies within it) and over the dark one by night.
    function test_readable_by_day_and_night() {
        const lum = c => [c.r, c.g, c.b].map(x => x <= 0.03928 ? x / 12.92 : Math.pow((x + 0.055) / 1.055, 2.4))
                                         .reduce((s, x, i) => s + x * [0.2126, 0.7152, 0.0722][i], 0)
        const ratio = (a, b) => { const x = lum(Qt.color(a)), y = lum(Qt.color(b)); return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05) }
        const was = Theme.dark
        for (const dark of [false, true]) {
            Theme.dark = dark
            for (const [words, ground] of [["tx", "card"], ["tx", "bg"], ["tx", "track"], ["tx2", "card"], ["tx2", "bg"], ["tx2", "track"],
                                           ["inkOnAcc", "acc"], ["inkOnAlert", "heat"]])
                verify(ratio(Theme[words], Theme[ground]) >= 4.5, `${dark ? "night" : "day"}: ${words} ${Theme[words]} over ${ground} ${Theme[ground]}: ${ratio(Theme[words], Theme[ground]).toFixed(2)}`)
            for (const ground of dark ? ["#000000", "#1a1a1a"] : ["#f5f5f5", "#ffffff"])
                for (const mark of ["way", "heat", "acc"])
                    verify(ratio(Theme[mark], ground) >= 3, `${dark ? "night" : "day"}: ${mark} over ${ground}: ${ratio(Theme[mark], ground).toFixed(2)}`)
        }
        Theme.dark = was
    }
    function test_nothing_known_yet() {
        for (const what of [panes, panels, cards]) {
            const face = made(what)
            verify(face); compare(face.model.calls.length, 0)
        }
    }
    function test_line_is_read_once_for_a_way() {
        const pane = made(panes, guiding), calls = pane.model.calls
        compare(calls.length, 1); compare(calls[0][0], "route"); compare(calls[0][1].number, 3)
        calls[0][2](true, { done: true, points: [[59.9, 10.7], [59.91, 10.7]] })
        compare(pane.place.route.length, 2)
        pane.model.state = Object.assign({}, guiding, { latitude: 59.901 })
        compare(calls.length, 1)
        pane.model.state = Object.assign({}, guiding, { way: 4 })
        compare(calls.length, 2); compare(calls[1][1].number, 4)
        pane.model.state = { phase: "browsing", way: 0 }
        compare(pane.place.route.length, 0)
        calls[1][2](true, { done: true, points: [[1, 1], [2, 2]] })       // too late: of a way that is gone
        compare(pane.place.route.length, 0)
    }
    function test_line_is_asked_again() {
        const pane = made(panes, guiding), calls = pane.model.calls
        calls[0][2](false, {})
        tryCompare(calls, "length", 2, 3000)
        calls[1][2](true, { done: true, points: [[59.9, 10.7], [59.91, 10.7]] })
        compare(pane.place.route.length, 2)
    }
    function test_presenter_away_and_back() {
        const pane = made(panes, guiding), calls = pane.model.calls
        calls[0][2](true, { done: true, points: [[59.9, 10.7], [59.91, 10.7]] })
        pane.model.available = false
        compare(pane.place.state.fix, "expired")                          // the last known place, and said so
        compare(pane.place.route.length, 2)
        pane.model.available = true                                       // another start may count its ways from 1 again
        compare(calls.length, 2)
    }
    function test_card_reads_no_line() { compare(made(cards, guiding).model.calls.length, 0) }
    function test_typing_is_core_s_word() {
        const pane = made(panes, { parked: true })                         // whatever the presenter says of it
        compare(pane.place.state.parked, false)
        pane.model.typing = true
        compare(pane.place.state.parked, true)
    }
    function test_newest_search_alone() {
        const pane = made(panes), calls = pane.model.calls
        for (const words of ["b", "be", "ber", "berl"]) pane.place.asked("search", words)
        compare(calls.length, 1); compare(calls[0][1].words, "b")
        calls[0][2](true, { done: true })
        compare(calls.length, 2); compare(calls[1][1].words, "berl")
        calls[1][2](true, { done: true })
        compare(calls.length, 2)
        pane.model.full = true
        pane.place.asked("search", "berlin")
        pane.model.full = false
        pane.place.asked("search", "berlin")                              // one that was not taken holds nothing up
        compare(calls.length, 3)
    }
    function test_what_is_asked() {
        const pane = made(panes), calls = pane.model.calls
        pane.place.asked("preview", "p7"); pane.place.asked("start", 5); pane.place.asked("stop", undefined)
        compare(calls.map(c => c[0]), ["preview", "start", "stop"])
        compare(calls[0][1].place, "p7"); compare(calls[1][1].number, 5)
    }
    function test_without_maps_it_says_so() {
        const pane = made(panes, { phase: "browsing", fix: "valid", maps: false })
        pane.width = 455
        compare(findChild(pane, "say").text, "No maps installed")
        pane.width = 910
        verify(findChild(pane, "fault").visible)
        compare(findChild(made(cards, { phase: "browsing", fix: "none", maps: false }), "road").text, "No maps installed")
        pane.width = 455
        pane.model.state = { phase: "browsing", fix: "valid", maps: true }
        verify(pane.place.map !== null)
        tryVerify(() => findChild(pane, "idle") === null)
    }
    function test_no_signs_over_the_search() {
        const pane = made(panes)
        pane.closable = true
        verify(findChild(pane, "close").visible)
        pane.place.search.open()
        verify(!findChild(pane, "close").visible)
        pane.place.search.close()
        verify(findChild(pane, "close").visible)
    }
    function test_search_asked_anew_after_the_presenter_was_away() {
        const pane = made(panes, { phase: "browsing", fix: "valid" }), calls = pane.model.calls
        pane.place.search.open(); pane.place.search.type("bran")
        compare(calls[calls.length - 1][1].words, "bran")
        const before = calls.length
        pane.model.available = false                                      // it never answered
        pane.model.available = true
        compare(calls.length, before + 1); compare(calls[before][0], "search"); compare(calls[before][1].words, "bran")
        pane.place.search.type("")
        pane.model.available = false; pane.model.available = true
        verify(calls.slice(before + 1).every(c => c[0] !== "search"))     // emptied, there is nothing to ask
    }
    function test_another_destination_while_guided() {
        const pane = made(panes, guiding), calls = pane.model.calls
        pane.place.search.open()
        pane.model.state = Object.assign({}, guiding, { offer: { number: 7, destination: "Hill Bakery", remaining_m: 2100, remaining_s: 300, kept: "", saved: false } })
        waitForRendering(pane)
        compare(findChild(pane, "place").text, "Hill Bakery")
        compare(findChild(pane, "minutes").text, "5 min")
        mouseClick(findChild(pane, "cancel"))                             // back: the offer goes, the guidance stays
        compare(calls[calls.length - 1][0], "drop")
        mouseClick(findChild(pane, "start"))
        compare(calls[calls.length - 1][0], "start"); compare(calls[calls.length - 1][1].number, 7)
        verify(pane.place.search.opened)                                  // until the presenter's word
        pane.model.state = Object.assign({}, guiding, { way: 7, destination: "Hill Bakery" })
        verify(!pane.place.search.opened)
    }
    function test_a_place_without_a_position() {
        const pane = made(panes, { phase: "browsing", fix: "none", maps: true }), calls = pane.model.calls
        pane.place.search.open()
        const offer = { number: 3, destination: "Old Library", remaining_m: 0, remaining_s: 0, kept: "", saved: false }
        pane.model.state = { phase: "browsing", fix: "none", maps: true, offer: Object.assign({ waits: true }, offer) }
        waitForRendering(pane)
        compare(findChild(pane, "place").text, "Old Library")
        verify(findChild(pane, "waits").visible)
        compare(findChild(pane, "waits").text, "The route waits for the car's position")
        verify(!findChild(pane, "start").visible && !findChild(pane, "minutes").visible)     // no time and no way that nobody knows
        mouseClick(findChild(pane, "save"))
        compare(calls[calls.length - 1][0], "keep"); compare(calls[calls.length - 1][1].saved, true)
        pane.model.state = { phase: "preview", preview: 4, fix: "valid", maps: true, offer: Object.assign({}, offer, { number: 4, remaining_m: 2100, remaining_s: 300, waits: false }) }
        waitForRendering(pane)
        verify(!findChild(pane, "waits").visible && findChild(pane, "start").visible)
        compare(findChild(pane, "minutes").text, "5 min")
    }
    function test_kept_places() {
        const pane = made(panes, { phase: "browsing", fix: "valid", latitude: 45.65, longitude: 25.6, maps: true, places: 1 }), calls = pane.model.calls
        compare(calls.length, 1); compare(calls[0][0], "places")
        calls[0][2](true, { done: true, places: [{ id: "k1", name: "Home", where: "Town", latitude: 45.66, longitude: 25.6, saved: true },
                                                 { id: "k2", name: "Old Library", where: "", latitude: 45.75, longitude: 25.6, saved: false }] })
        pane.place.search.open()
        const list = findChild(pane, "results")
        compare(list.count, 2)                                            // while driving too: a tap is enough
        verify(list.itemAtIndex(0).away > 1000 && list.itemAtIndex(0).away < 1200)
        mouseClick(list.itemAtIndex(1))
        compare(calls[1][0], "preview"); compare(calls[1][1].place, "k2")
        const all = findChild(pane, "forgetHistory")
        mouseClick(all); compare(calls.length, 2)                         // the first tap only asks
        mouseClick(all); compare(calls[2][0], "forget"); compare(calls[2][1].history, true)
        pane.model.state = { phase: "preview", preview: 5, fix: "valid", way: 0, maps: true, places: 1, offer: { number: 5, destination: "Old Library", kept: "k2", saved: false } }
        waitForRendering(pane)                                            // the two buttons side by side
        mouseClick(findChild(pane, "save"))
        compare(calls[3][0], "keep"); compare(calls[3][1].saved, true)
        mouseClick(findChild(pane, "forget"))
        compare(calls[4][0], "forget"); compare(calls[4][1].place, "k2")
        pane.model.state = { phase: "browsing", places: 2, maps: true }
        compare(calls[5][0], "places")
        calls[5][2](true, { done: true, places: [] })
        compare(list.count, 0)
        verify(!all.visible)
    }
    function test_signs() {
        const pane = made(panes)
        pane.closable = pane.foldable = true
        let closed = 0, folded = 0
        pane.close.connect(() => ++closed); pane.fold.connect(() => ++folded)
        mouseClick(findChild(pane, "close")); mouseClick(findChild(pane, "fold"))
        compare([closed, folded], [1, 1])
        pane.cornered = true
        verify(findChild(pane, "fold").y >= 60)                           // under the shell's own
    }
}
