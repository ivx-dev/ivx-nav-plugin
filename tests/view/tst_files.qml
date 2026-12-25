import QtQuick
import QtTest

// The map is read from this unit's files, and nothing is asked of the network.
TestCase {
    name: "Files"
    function test_gate_data() {
        return [{ to: "file:///data/maps/style.json", open: true }, { to: "pmtiles://file:///data/maps/tiles.pmtiles", open: true },
                { to: "https://example.org/style.json", open: false }, { to: "http://127.0.0.1/x", open: false },
                { to: "pmtiles://https://example.org/tiles.pmtiles", open: false }, { to: "file://example.org/share/x", open: false },
                { to: "//example.org/x", open: false }, { to: "", open: false }]
    }
    function test_gate(row) {
        const before = bench.held()
        compare(bench.through(row.to), row.open ? row.to : "qrc:/held")
        compare(bench.held() - before, row.open ? 0 : 1)
    }
}
