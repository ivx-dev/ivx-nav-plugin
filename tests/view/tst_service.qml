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
        property var state: ({})
        property var calls: []                       // [operation, arguments, answer]
        property bool full: false                    // 8 calls under way: no more is taken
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
        compare(findChild(pane, "say").text, "No destination")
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
