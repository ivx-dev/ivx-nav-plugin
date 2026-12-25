import QtQuick
import QtTest
import NavigationView

// Mapbox's marks on every map of theirs, whole and uncovered; and why there is no map. There is no key here, so nothing is asked.
TestCase {
    id: test
    name: "Marks"
    when: windowShown
    width: 1280; height: 400
    visible: true
    property var drive: bench.drive()
    Pane { id: pane; width: 455; height: 400; state: test.drive.state; route: test.drive.route; style: "mapbox://styles/mapbox/navigation-night-v1" }

    function box(item) { return item.mapToItem(pane, Qt.rect(0, 0, item.width, item.height)) }
    function test_marks_data() { return [439, 455, 640, 894, 910, 1280].map(w => ({ tag: w, w: w })) }
    function test_marks(row) {
        pane.width = row.w
        const logo = findChild(pane, "wordmark"), words = findChild(pane, "marks"), trip = findChild(pane, "trip")
        compare(logo.status, Image.Ready)
        for (const word of ["© Mapbox", "© OpenStreetMap", "Improve this map"]) verify(words.text.indexOf(word) >= 0, word)
        for (const mark of [logo, words]) {
            const b = box(mark), t = box(trip)
            verify(mark.visible && mark.opacity === 1 && b.width > 0)
            verify(b.x >= 0 && b.right <= pane.width && b.bottom <= pane.height, "inside")
            verify(b.y >= t.bottom || b.x >= t.right || b.right <= t.x, "not under the trip's line")
        }
        verify(box(logo).right < box(words).x, "beside each other")
    }
    function test_no_key() {
        compare(pane.map.canvas.fault, "key")
        verify(findChild(pane, "fault").visible)
        compare(findChild(pane, "fault").text, "The map has no key yet")
    }
}
