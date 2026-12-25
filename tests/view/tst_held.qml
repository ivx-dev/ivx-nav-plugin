import QtQuick
import QtTest
import Navigation.View

// A map of an address that is not let through: the view says that there is none.
TestCase {
    name: "Held"
    when: windowShown
    width: 910; height: 400
    visible: true
    Place { id: panel; width: 910; height: 400; state: ({ phase: "browsing", fix: "none" }); style: "" }
    function test_held() {
        const before = bench.held()
        panel.style = "https://example.org/style.json"
        tryCompare(panel.map.canvas, "failed", true, 5000)
        verify(findChild(panel, "fault").visible)
        verify(bench.held() > before)
    }
    // The style is here, but it names tiles that are not: the map's library is what asks for those.
    function test_held_within_a_style() {
        const before = bench.held()
        panel.style = JSON.stringify({ version: 8, sources: { far: { type: "vector", url: "https://example.org/tiles.json" } },
                                       layers: [{ id: "far", type: "line", source: "far", "source-layer": "roads" }] })
        tryVerify(() => bench.held() > before, 5000)
    }
}
