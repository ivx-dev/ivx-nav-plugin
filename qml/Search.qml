import QtQuick
import Navigation.Items
import "Guide.js" as Guide

// The search of Godwit's NavApp.qml: the field, the keyboard (parked only), the results, the route to look at, Start.
// The field takes a real keyboard at every size. Narrower than 880 there is no room for the keys here: the shell's keyboard comes.
Rectangle {
    id: search
    required property var state
    property size corner: Qt.size(0, 0)
    property bool opened: false
    property string query
    signal asked(string what, var value)

    readonly property bool wide: width >= 880
    // Typing needs a car that is known to stand (the Vehicle Observer's word, through the state)
    readonly property bool parked: state.parked === true
    // Before anything is typed: the kept places, which a tap is enough for, also while driving
    readonly property var kept: state.kept_places || []
    readonly property var rows: query !== "" ? (state.found ? state.results || [] : []) : kept
    readonly property bool history: query === "" && kept.some(p => !p.saved)
    readonly property var preview: state.offer || null       // also while another way is guided
    readonly property bool waits: !!preview && preview.waits === true   // no position yet: the place alone
    color: Theme.bg
    visible: opened

    // Every way in and out of the field: the keys here, a real keyboard, the shell's keyboard.
    onQueryChanged: if (words.text !== query) words.text = query
    function write() {
        if (!parked) return
        words.forceActiveFocus()
        if (!wide) Qt.inputMethod.show()
    }
    function leave() { if (words.activeFocus && !wide) Qt.inputMethod.hide(); words.focus = false }
    function first() { if (rows.length > 0 && !preview) asked("preview", rows[0].id) }
    readonly property bool looks: !!preview           // each state brings the preview anew: only its coming ends the typing
    onLooksChanged: if (looks) leave()
    onOpenedChanged: if (!opened) leave()
    onWideChanged: if (opened && wide) Qt.inputMethod.hide()
    function open() { query = ""; opened = true; write() }
    function close() { opened = false; if (preview) asked("drop", null) }
    function type(q) { if (preview) asked("drop", null); query = q; asked("search", q) }       // who types looks for another place
    // Start was pressed, and the presenter's word is awaited
    property bool started: false
    onStateChanged: if (started && state.phase === "guiding" && !state.offer) { started = false; opened = false }

    // Guidance that something else started, Nina's word: what was looked for here is not wanted any more. By where to, for a new way to the same place is none
    // of a person's; and a question of hers changes nothing, so the search stays under it.
    readonly property string guided: state.phase === "guiding" ? state.destination || "?" : ""
    onGuidedChanged: if (guided !== "" && opened && !started) { opened = false; query = ""; asked("search", "") }

    // Nothing underneath also reacts to a press
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: w => w.accepted = true }

    Item {
        id: body
        x: 24; y: search.corner.height && !search.wide ? 4 : 18
        width: parent.width - 48
        height: parent.height - y - 18
        // The first line stands between the shell's signs, and with them everything else below it
        readonly property real side: search.width < 500 ? 0 : Math.max(0, search.corner.width - 20)   // beside the middle the shell has no signs here
        readonly property bool under: !search.wide || side > 0

        Rectangle {
            id: cancel
            objectName: "cancel"
            x: body.side
            width: search.wide ? 150 : 110; height: 56; radius: 28
            color: cancelTap.pressed ? Theme.accSoft : Theme.track
            Row {
                anchors.centerIn: parent
                spacing: 6
                Icon { anchors.verticalCenter: parent.verticalCenter; name: "chevron-back"; size: 24; color: Theme.tx }
                Label { anchors.verticalCenter: parent.verticalCenter; text: search.preview ? "Back" : "Cancel"; font.pixelSize: 19; font.weight: Font.DemiBold }
            }
            TapHandler { id: cancelTap; onTapped: search.preview ? search.asked("drop", null) : search.close() }
        }
        Rectangle {
            id: field
            anchors.left: cancel.right
            anchors.leftMargin: 12
            width: body.width - 2 * body.side - cancel.width - 12 - (body.under ? 0 : 380 + 20)
            height: 56
            radius: 28
            color: Theme.track
            Icon { x: 20; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 22; color: Theme.tx2 }
            TapHandler { onTapped: search.write() }
            Label {
                objectName: "hint"
                visible: search.query === ""
                x: 54
                width: parent.width - 64
                anchors.verticalCenter: parent.verticalCenter
                text: search.wide ? "Search destinations" : search.parked ? "Destination" : "Typing is available in Park"
                color: Theme.tx2
                font.pixelSize: search.wide || search.parked ? 20 : 16
                elide: Text.ElideRight
            }
            TextInput {
                id: words
                objectName: "query"
                x: 54
                width: parent.width - 54 - (search.query ? 60 : 10)
                anchors.verticalCenter: parent.verticalCenter
                clip: true
                color: Theme.tx
                font.family: Theme.font
                font.pixelSize: 20
                inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                // Where the keys are here, the shell's keyboard stays away: it comes for a field that it may write in.
                readOnly: search.wide || !search.parked
                onActiveFocusChanged: cursorVisible = activeFocus && search.parked
                onTextEdited: search.type(text)
                onAccepted: search.first()
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Escape) { search.close(); event.accepted = true; return }
                    if (!search.wide || !search.parked || event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) return
                    if (event.key === Qt.Key_Backspace) search.type(search.query.slice(0, -1))
                    else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) search.first()
                    else if (event.text !== "" && event.text >= " " && event.key !== Qt.Key_Delete) search.type(search.query + event.text)
                    else return
                    event.accepted = true
                }
            }
            Icon {
                visible: search.query !== ""
                anchors.right: parent.right; anchors.rightMargin: 18
                anchors.verticalCenter: parent.verticalCenter
                name: "close-circle"; size: 24; color: Theme.tx2
                TapHandler { onTapped: { search.query = ""; search.write() } }
            }
        }
        Keyboard {
            objectName: "keyboard"
            visible: search.wide && search.parked
            anchors.top: field.bottom
            anchors.topMargin: 14
            anchors.bottom: parent.bottom
            width: parent.width - 380 - 20
            enterLabel: "Search"
            enterEnabled: search.rows.length > 0
            onKey: ch => search.type(search.query + ch)
            onBackspace: search.type(search.query.slice(0, -1))
            onEnter: search.first()
        }
        Tile {
            objectName: "locked"
            visible: search.wide && !search.parked
            anchors.top: field.bottom
            anchors.topMargin: 14
            anchors.bottom: parent.bottom
            width: parent.width - 380 - 20
            Column {
                anchors.centerIn: parent
                spacing: 10
                Icon { anchors.horizontalCenter: parent.horizontalCenter; name: "lock-closed-outline"; size: 40; color: Theme.tx2 }
                Label { anchors.horizontalCenter: parent.horizontalCenter; text: "Typing is available in Park"; font.pixelSize: 20; font.weight: Font.DemiBold }
                Label { anchors.horizontalCenter: parent.horizontalCenter; text: search.kept.length ? "Choose a saved place or a recent destination." : "Ask for the destination instead."; color: Theme.tx2; font.pixelSize: 16 }
            }
        }

        // Results, or the chosen place's route
        Tile {
            id: right
            x: parent.width - width
            y: !body.under ? 0 : field.height + (search.wide ? 14 : 8)
            width: search.wide ? 380 : parent.width
            height: parent.height - y
            readonly property bool low: search.wide && height < 260
            Item {
                id: head
                width: parent.width
                height: search.wide ? 52 : 8
                Label {
                    visible: search.wide
                    x: 22; anchors.verticalCenter: parent.verticalCenter
                    text: search.waits ? "Place" : search.preview ? "Route" : search.state.problem ? Guide.problem(search.state.problem) : search.query !== "" ? "Results" : "Destinations"
                    font.pixelSize: 20; font.weight: Font.DemiBold
                }
            }
            ListView {
                id: list
                objectName: "results"
                visible: !search.preview
                anchors { top: head.bottom; left: parent.left; right: parent.right; bottom: parent.bottom; margins: 10; topMargin: 0 }
                clip: true
                bottomMargin: !search.wide && Qt.inputMethod.visible ? 170 : 0      // what the shell's keyboard covers can be drawn up
                spacing: 2
                model: search.rows.length
                boundsBehavior: Flickable.StopAtBounds
                delegate: Rectangle {
                    id: res
                    required property int index
                    readonly property var r: search.rows[index] || ({})
                    width: list.width
                    height: 60
                    radius: 14
                    readonly property bool known: search.query === ""
                    readonly property var away: known ? Guide.away(search.state, r) : r.away_m
                    color: index === 0 && !known ? Theme.accSoft : "transparent"
                    Icon { x: 14; anchors.verticalCenter: parent.verticalCenter; name: !res.known ? "location-outline" : res.r.saved ? "star" : "time-outline"; size: 22; color: Theme.acc }
                    Column {
                        x: 50
                        width: parent.width - 50 - 80
                        anchors.verticalCenter: parent.verticalCenter
                        Label { width: parent.width; text: res.r.name || ""; font.pixelSize: 17; font.weight: Font.DemiBold; elide: Text.ElideRight }
                        Label { width: parent.width; visible: text !== ""; text: res.r.where || ""; color: Theme.tx2; font.pixelSize: 13; elide: Text.ElideRight }
                    }
                    Num {
                        visible: Guide.known(res.away)
                        anchors.right: parent.right; anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        text: Guide.distance(res.away); color: Theme.tx2; font.pixelSize: 14; font.weight: Font.DemiBold
                    }
                    TapHandler { onTapped: search.asked("preview", res.r.id) }
                }
                // A second tap, within four seconds: nothing is gone by one slip of a finger
                footer: Item {
                    width: list.width
                    height: search.history ? 60 : 0
                    visible: search.history
                    Rectangle {
                        objectName: "forgetHistory"
                        property bool sure: false
                        anchors { fill: parent; topMargin: 6; bottomMargin: 6 }
                        radius: 24
                        color: sure ? Theme.heat : Theme.track
                        Label { anchors.centerIn: parent; text: parent.sure ? "Tap again to delete" : "Delete history"; color: parent.sure ? Theme.inkOnAlert : Theme.tx2; font.pixelSize: 16; font.weight: Font.DemiBold }
                        Timer { id: calm; interval: 4000; onTriggered: parent.sure = false }
                        TapHandler { onTapped: if (parent.sure) { parent.sure = false; search.asked("forget", "") } else { parent.sure = true; calm.restart() } }
                    }
                }
                Label {
                    objectName: "nothing"
                    visible: search.rows.length === 0 && search.query !== ""
                    anchors.centerIn: parent
                    text: search.state.found ? "No places match" : "Searching"
                    color: Theme.tx2
                    font.pixelSize: 16
                }
            }
            Column {
                visible: !!search.preview
                anchors.top: head.bottom
                anchors.topMargin: right.low ? 0 : 10
                x: 22
                width: parent.width - 44
                spacing: right.low ? 4 : 10
                Label { objectName: "place"; width: parent.width; text: search.preview ? search.preview.destination : ""; font.pixelSize: 26; font.weight: Font.DemiBold; wrapMode: Text.WordWrap; maximumLineCount: right.low ? 1 : 2; elide: Text.ElideRight }
                Label { objectName: "waits"; visible: search.waits; width: parent.width; text: "The route waits for the car's position"; color: Theme.tx2; font.pixelSize: 16; wrapMode: Text.WordWrap }
                Row {
                    visible: !search.waits
                    spacing: 14
                    Num { id: min; objectName: "minutes"; text: Guide.minutes(search.preview ? search.preview.remaining_s : undefined); font.pixelSize: 40; font.weight: Font.DemiBold }
                    Num { anchors.baseline: min.baseline; text: Guide.distance(search.preview ? search.preview.remaining_m : undefined); color: Theme.tx2; font.pixelSize: 18 }
                }
                Label { objectName: "arrive"; visible: !search.waits; text: "Arrive " + (search.preview ? Guide.clock(new Date(Date.now() + (search.preview.remaining_s || 0) * 1000)) : ""); color: Theme.tx2; font.pixelSize: 16 }
            }
            // To save the place, and to forget it
            Row {
                visible: !!search.preview
                anchors { right: parent.right; rightMargin: 14; bottom: parent.bottom; bottomMargin: right.low ? 72 : 90 }
                spacing: 10
                component Do: Rectangle {
                    id: it
                    property string icon
                    property color ink: Theme.tx2
                    signal tapped
                    width: 48; height: 48; radius: 24
                    color: Theme.track
                    Icon { anchors.centerIn: parent; name: it.icon; size: 22; color: it.ink }
                    TapHandler { onTapped: it.tapped() }
                }
                Do { objectName: "forget"; visible: !!search.preview && !!search.preview.kept; icon: "trash-outline"; onTapped: search.asked("forget", search.preview.kept) }
                Do { objectName: "save"; readonly property bool on: !!search.preview && search.preview.saved === true; icon: on ? "star" : "star-outline"; ink: on ? Theme.acc : Theme.tx2; onTapped: search.asked("keep", !on) }
            }
            Rectangle {
                objectName: "start"
                visible: !!search.preview && !search.waits
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 22; bottomMargin: right.low ? 10 : 18 }
                height: right.low ? 54 : 60; radius: 30
                color: Theme.acc
                Row {
                    anchors.centerIn: parent
                    spacing: 10
                    Icon { name: "navigate"; color: Theme.inkOnAcc; size: 22; anchors.verticalCenter: parent.verticalCenter }
                    Label { text: "Start"; color: Theme.inkOnAcc; font.pixelSize: 19; font.weight: Font.DemiBold; anchors.verticalCenter: parent.verticalCenter }
                }
                TapHandler { onTapped: { search.started = true; search.asked("start", search.preview.number) } }
            }
        }
    }
}
