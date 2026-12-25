import QtQuick
import QtTest
import NavigationView

// A map of an address that is not let through: it says so, and nobody was asked.
TestCase {
    name: "Held"
    when: windowShown
    width: 455; height: 400
    visible: true
    Panel { id: panel; width: 455; height: 400; state: ({ phase: "browsing", fix: "none" }); style: "" }
    function test_held() {
        const asked = bench.requests(), held = bench.refused()
        panel.style = "https://example.org/style.json"
        tryCompare(panel.map.canvas, "fault", "network", 5000)
        compare(findChild(panel, "fault").text, "The map's provider cannot be reached")
        compare(bench.requests(), asked)
        verify(bench.refused() > held)
        verify(!findChild(panel, "marks").visible)      // it is no map of Mapbox's
    }
}
