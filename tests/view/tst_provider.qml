import QtQuick
import QtTest

// What may leave the machine. The token here is made up.
TestCase {
    name: "Provider"
    readonly property string box: "mapbox://styles/mapbox/navigation-night-v1"
    readonly property string good: "https://api.mapbox.com/v4/x.json?access_token=pk.made.up"
    function test_gate_data() {
        return [{ tag: "Mapbox with a token", style: box, token: "pk.made.up", to: good, open: true },
                { tag: "no token", style: box, token: "", to: good, open: false },
                { tag: "the town", style: "{}", token: "pk.made.up", to: good, open: false },
                { tag: "another host", style: box, token: "pk.made.up", to: "https://events.mapbox.com/events/v2", open: false },
                { tag: "a host that looks like it", style: box, token: "pk.made.up", to: "https://api.mapbox.com.example.org/", open: false },
                { tag: "a user that looks like it", style: box, token: "pk.made.up", to: "https://api.mapbox.com@example.org/", open: false },
                { tag: "not https", style: box, token: "pk.made.up", to: "http://api.mapbox.com/v4/x.json", open: false }]
    }
    function test_gate(row) {
        const asked = bench.requests()
        compare(bench.through(row.style, row.token, row.to), row.open ? row.to : "qrc:/held")
        compare(bench.requests() - asked, row.open ? 1 : 0)
    }
    function test_fault_data() {
        return [{ said: "loading style failed: HTTP status code 401", is: "refused" }, { said: "loading style failed: HTTP status code 429", is: "refused" },
                { said: "loading style failed: Host api.mapbox.com not found", is: "network" }, { said: "loading style failed: HTTP status code 0", is: "network" },
                { said: "0:invalid value", is: "style" }]
    }
    function test_fault(row) { compare(bench.fault(row.said), row.is) }
    function test_z_limit() {                            // the last one here: after it nothing is let through
        let through = 0
        for (let i = 0; i < 3100; ++i) through += bench.through(box, "pk.made.up", good) === good
        compare(bench.requests(), 3000)
        verify(through < 3000)
        compare(bench.fault("loading style failed: HTTP status code 0"), "limit")
    }
    function test_token_not_printed() {
        const said = bench.clean('failed: https://api.mapbox.com/a?access_token=pk.eyJ1.abc-_9&b=1 and pk.eyJ1.abc-_9 and sk.x.y')
        verify(said.indexOf("eyJ1") < 0 && said.indexOf("sk.x") < 0, said)
        verify(said.indexOf("&b=1") > 0, said)
    }
}
