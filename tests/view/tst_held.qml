import QtQuick
import QtTest
import NavigationView

// A map of an address that is not let through: the view says that there is none.
TestCase {
    name: "Held"
    when: windowShown
    width: 910; height: 400
    visible: true
    Panel { id: panel; width: 910; height: 400; state: ({ phase: "browsing", fix: "none" }); style: "" }
    function test_held() {
        const before = bench.held()
        panel.style = "https://example.org/style.json"
        tryCompare(panel.map.canvas, "failed", true, 5000)
        verify(findChild(panel, "fault").visible)
        verify(bench.held() > before)
    }
}
