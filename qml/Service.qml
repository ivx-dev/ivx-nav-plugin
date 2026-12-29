import QtQuick

// Between IVI Core's `model` (the presenter's state, apps/NavigationView) and the faces, which draw a `state` and ask.
QtObject {
    id: service
    required property QtObject model
    property bool lined: true           // false: nobody draws the way
    // Typing is allowed while the car is known to be parked: IVI Core's word. What is shown while the presenter is away may be old.
    readonly property var state: Object.assign({ phase: "browsing", fix: "none" }, model.state, { parked: model.typing === true, kept_places: places },
                                               model.available || !model.state.fix || model.state.fix === "none" ? {} : { fix: "expired" })
    // The map by day or by night: IVI Core's word (ivx-docs IVX-HMI-DAY); an older one that says none has the night. maps/build.sh makes both.
    readonly property string style: model.state.styles ? model.state.styles + (model.mode === "day" ? "/3d" : "/night") + "/style.json" : ""
    // Godwit's own colours by day or by night, by the same word (none said: the night). Theme is one for all the faces, and every face
    // that is alive has IVI Core's one mode, so each face's service says the same; this is the one place that says it in a car.
    readonly property bool dark: model.mode !== "day"
    onDarkChanged: Theme.dark = dark
    property var route: []

    // The line of a way is read once for each number.
    readonly property int way: model.available ? model.state.way || 0 : -1
    property int read: -1               // -1: none; asked anew after the presenter was away, which counts from the beginning then
    onWayChanged: fetch()
    Component.onCompleted: { Theme.dark = dark; fetch(); fetchPlaces() }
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

    // The kept places are read once for each change of them.
    property var places: []
    readonly property int change: lined && model.available ? model.state.places || -1 : -1   // counted from 1
    property int have: -1
    onChangeChanged: fetchPlaces()
    function fetchPlaces() {
        if (change === have) return
        have = change
        if (change < 0) return
        const number = change
        if (!model.call("places", {}, (came, reply) => {
            if (service.change !== number) return
            if (came && reply.places) service.places = reply.places
            else { service.have = -1; service.againPlaces.restart() }
        })) { have = -1; againPlaces.restart() }
    }
    property Timer againPlaces: Timer { interval: 1000; onTriggered: service.fetchPlaces() }

    // The maps of this car are read while their panel is open, once for each change of them.
    property bool mapsOpen: false
    property var maps: null
    readonly property int mapsChange: mapsOpen && model.available ? model.state.maps_change || -1 : -1
    property int mapsHave: -1
    onMapsChangeChanged: fetchMaps()
    function fetchMaps() {
        if (mapsChange === mapsHave) return
        mapsHave = mapsChange
        if (mapsChange < 0) return
        const number = mapsChange
        if (!model.call("maps", {}, (came, reply) => {
            if (service.mapsChange !== number) return
            if (came && reply.maps) service.maps = reply.maps
            else { service.mapsHave = -1; service.againMaps.restart() }
        })) { mapsHave = -1; againMaps.restart() }
    }
    property Timer againMaps: Timer { interval: 1000; onTriggered: service.fetchMaps() }
    function askMaps(what, region) { model.call(what, !region ? {} : typeof region === "string" ? { region: region } : region, (came, reply) => { if (came && reply.maps) service.maps = reply.maps }) }

    // Of what is typed only the newest is asked for, one at a time.
    // The presenter back from a crash knows of no search: the last one is asked anew.
    property string last: ""
    readonly property bool there: model.available === true
    onThereChanged: { asking = false; next = null; if (there && last) ask("search", last) }
    property bool asking: false
    property var next: null
    function ask(what, value) {
        if (what.startsWith("map")) return askMaps(what, value)
        if (what !== "search") return void model.call(what, what === "preview" ? { place: value } : what === "start" ? { number: value }
                                                              : what === "keep" ? { saved: value } : what === "forget" ? (value ? { place: value } : { history: true }) : {})
        last = value || ""
        if (!value) return
        if (asking) { next = value; return }
        asking = model.call("search", { words: value }, () => {
            service.asking = false
            if (service.next) { const words = service.next; service.next = null; service.ask("search", words) }
        })
    }
}
