.pragma library
// Godwit's: DemoData.js DIRS, Ring.js urgCol, Hmi.qml urg, distParts and fmtMins. In metres and seconds; kilometres and
// the 24-hour clock are the choices of its settings that we take.
var DIRS = {
    depart: "navigate", straight: "arrow-up", slight: "trending-up", slightL: "trending-up-back",
    right: "return-up-forward", left: "return-up-back", sharpR: "return-down-forward", sharpL: "return-down-back",
    uturn: "arrow-undo", exitR: "trending-up", exitL: "trending-up-back", merge: "arrow-up", round: "sync",
    ferry: "boat", arrive: "flag"
}
function icon(step) { return step && DIRS[step.turn] || "" }

function known(n) { return typeof n === "number" && isFinite(n) && n >= 0 }
// From the car to a place, straight; unknown without a position
function away(state, p) {
    if (state.fix !== "valid" || typeof state.latitude !== "number") return undefined
    var r = Math.PI / 180, x = (p.longitude - state.longitude) * r * Math.cos((p.latitude + state.latitude) / 2 * r)
    return 6371008.8 * Math.sqrt(x * x + Math.pow((p.latitude - state.latitude) * r, 2))
}
function distance(m) {
    if (!known(m)) return "–"
    return m < 160 ? Math.round(m / 50) * 50 + " m" : (m / 1000).toFixed(1) + " km"
}
function minutes(s) {
    if (!known(s)) return "–"
    var m = Math.max(1, Math.round(s / 60))
    return m < 60 ? m + " min" : Math.floor(m / 60) + " h" + (m % 60 ? " " + (m % 60) + " min" : "")
}
function clock(date) { return ("0" + date.getHours()).slice(-2) + ":" + ("0" + date.getMinutes()).slice(-2) }

// How near the turn is, 0 to 1 over the last 0.6 miles, and its colour: cyan, lime, amber, red-amber.
var CYAN = [0x48, 0xe6, 0xfe], LIME = [0x74, 0xfe, 0x00], AMBER = [0xff, 0xc1, 0x07], RED = [0xff, 0x54, 0x53]
function urgency(step) { return !step || step.turn === "arrive" || !known(step.in_m) ? 0 : Math.min(1, Math.max(0, 1 - step.in_m / 965.6)) }
function mix(a, b, t) { return a.map(function (x, i) { return x + (b[i] - x) * t }) }
function urgent(u) {
    var c = u < 0.5 ? mix(CYAN, LIME, u * 2) : u < 0.85 ? mix(LIME, AMBER, (u - 0.5) / 0.35)
          : mix(AMBER, mix(AMBER, RED, 0.45), (u - 0.85) / 0.15)
    return Qt.rgba(c[0] / 255, c[1] / 255, c[2] / 255, 1)
}
// Hmi.driveView: street level for a turn just ahead, wider for a long first leg.
function zoomFor(step) { return !step || !known(step.in_m) ? 15 : step.in_m < 805 ? 17 : step.in_m < 4828 ? 16 : 15 }
// A map's data is of a day: "2026-12-24" as it is said
function day(version) {
    var m = /^(\d{4})-(\d\d)-(\d\d)$/.exec(version || "")
    return m && +m[2] >= 1 && +m[2] <= 12 ? +m[3] + " " + ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"][m[2] - 1] + " " + m[1] : version || ""
}
function room(mb) { return mb < 1000 ? mb + " MB" : (mb / 1000).toFixed(1) + " GB" }
// What stands under a map's name
function mapSays(m) {
    var of = mapOf(m) + (m.search ? " · house numbers: " + day(m.search) : "")
    switch (m.is) {
    case "disk": return "On the car's map disk · " + of
    case "here": return m.newer ? "On the car · " + of + " · newer: " + day(m.newer) : "On the car · " + of
    case "loading": return "Loading · " + m.percent + "%"
    case "checking": return "Checking what came"
    case "stopped": return "Stopped at " + m.percent + "%"
    default: return m.part ? of : "Not on the car · " + of
    }
}
// The search of a region's map alone, as a person knows it: by what it has more
function partName(name) { return "House numbers for " + name }
function mapOf(m) { return day(m.version) + " · " + room(m.size_mb) }
// Why the maps' last wish was not done
function mapsProblem(m) {
    switch (m.problem) {
    case "no_folder": return "The car's software must be updated first"
    case "no_server": return "This car has no address for maps"
    case "not_reached": return "The map server is not reached"
    case "refused": return "The list of maps is not this car's"
    case "ended": return "The list of maps is out of date"
    case "no_room": return "No room: needs " + room(m.needs_mb) + ", has " + room(m.has_mb)
    case "broken": return m.problem_part ? "What came is broken. It was thrown away" : "The map came broken. It was thrown away"
    case "not_there": return "The server does not have it"
    case "not_written": return "It could not be written"
    case "no_fit": return "The map that it is for is not on the car"
    case "guiding": return "Not while the map guides"
    default: return ""
    }
}
// Why a route was not made, in Godwit's words
function problem(p) { return p === "no_route" ? "No route found" : p === "no_routing" ? "Routing is not installed" : "" }
