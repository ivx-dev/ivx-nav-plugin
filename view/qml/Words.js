.pragma library
// Numbers as a person reads them while driving.
function known(n) { return typeof n === "number" && isFinite(n) && n >= 0 }
function distance(m) {
    if (!known(m)) return "–"
    if (m >= 9950) return Math.round(m / 1000) + " km"
    if (m >= 995) return (m / 1000).toFixed(1) + " km"
    if (m >= 95) return Math.round(m / 50) * 50 + " m"
    return Math.max(10, Math.round(m / 10) * 10) + " m"
}
function minutes(s) {
    if (!known(s)) return "–"
    const m = Math.max(1, Math.round(s / 60))
    return m < 60 ? m + " min" : Math.floor(m / 60) + " h " + (m % 60 < 10 ? "0" : "") + m % 60
}
function turn(next) {
    if (!next) return ""
    return { left: "Turn left", right: "Turn right", straight: "Straight on", arrive: "Arrive" }[next.turn] || ""
}
