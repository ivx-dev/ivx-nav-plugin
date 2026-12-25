import QtQuick

// Between IVI Core's `model` (the presenter's state, apps/NavigationView) and the faces, which draw a `state` and ask.
QtObject {
    id: service
    required property QtObject model
    property bool lined: true           // false: nobody draws the way
    // Typing is allowed while the car is known to be parked: IVI Core's word. What is shown while the presenter is away may be old.
    readonly property var state: Object.assign({ phase: "browsing", fix: "none" }, model.state, { parked: model.typing === true },
                                               model.available || !model.state.fix || model.state.fix === "none" ? {} : { fix: "expired" })
    readonly property string style: model.state.style || ""
    property var route: []

    // The line of a way is read once for each number.
    readonly property int way: model.available ? model.state.way || 0 : -1
    property int read: -1               // -1: none; asked anew after the presenter was away, which counts from the beginning then
    onWayChanged: fetch()
    Component.onCompleted: fetch()
    function fetch() {
        if (!lined || way === read) return
        if (way < 0) { read = -1; return }
        const number = way
        read = number
        if (!number) { route = []; return }
        if (!model.call("route", { number: number }, (came, reply) => {
            if (service.way !== number) return
            if (came && reply.points) service.route = reply.points
            else { service.read = -1; service.again.restart() }
        })) { read = -1; again.restart() }
    }
    property Timer again: Timer { interval: 1000; onTriggered: service.fetch() }

    // Of what is typed only the newest is asked for, one at a time.
    property bool asking: false
    property var next: null
    function ask(what, value) {
        if (what !== "search") return void model.call(what, what === "preview" ? { place: value } : what === "start" ? { number: value } : {})
        if (!value) return
        if (asking) { next = value; return }
        asking = model.call("search", { words: value }, () => {
            service.asking = false
            if (service.next) { const words = service.next; service.next = null; service.ask("search", words) }
        })
    }
}
