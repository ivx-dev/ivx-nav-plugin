// Navigation (IVX-INF 4.1, INF-T08, INF-T09), offline. "On lost fix suspend advancing progress and suppress
// invalid prompts. On reroute replace the route revision and invalidate older prompts." "A new query invalidates prior
// results." "A preview never starts guidance." Nothing here opens a network but the load of a map that a person
// asked for (Maps.hh), and that says nothing of the car.
#include "lib/NavigationPlugin.hh"

#include "Kept.h"
#include "ParamsConfig.hh"
#include "TimerService.hh"
#include "lib/ivx_plugin_codecs.hh"
#include "model.h"

#include <pb_encode.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <string_view>

namespace system_navigation {
namespace {

namespace rt = ::theia::runtime;
using namespace system_ivx_plugin;
using std::chrono::milliseconds;

// Cut to its field, never through the middle of a letter.
template <size_t N> void put(char (&to)[N], std::string_view from) {
    size_t n = std::min(from.size(), N - 1);
    if (n < from.size()) while (n && (static_cast<unsigned char>(from[n]) & 0xC0) == 0x80) --n;
    to[from.copy(to, n)] = '\0';
}

// The stand-in search's world: invented places, none of them anyone's.
struct Known { const char *id, *name; double latitude, longitude; };
constexpr Known Places[] = {
    {"harbour", "The Harbour", 59.9050, 10.7400}, {"station", "Central Station", 59.9110, 10.7520},
    {"bakery", "Hill Bakery", 59.9300, 10.7600},  {"library", "Old Library", 59.9200, 10.7300},
    {"school", "North School", 59.9400, 10.7700},
};
// What it reads of the car: where it is, and nothing that is not needed for that. Three seconds without a publication: lost.
enum Signal { Latitude, Longitude, Heading, Speed_, Fix };
std::vector<ivx::vehicle::Row> signals() {
    using ivx::vehicle::Kind;
    const auto row = [](std::string_view path, float low, float high) {
        ivx::vehicle::Row r;
        r.path = path, r.low = low, r.high = high, r.age = 3000;
        return r;
    };
    auto fix = row("Vehicle.CurrentLocation.GNSSReceiver.FixType", 0, 8);
    fix.kind = Kind::Word;
    fix.words = {"NONE", "TWO_D", "TWO_D_SATELLITE_BASED_AUGMENTATION", "TWO_D_GROUND_BASED_AUGMENTATION", "TWO_D_SATELLITE_AND_GROUND_BASED_AUGMENTATION",
                 "THREE_D", "THREE_D_SATELLITE_BASED_AUGMENTATION", "THREE_D_GROUND_BASED_AUGMENTATION", "THREE_D_SATELLITE_AND_GROUND_BASED_AUGMENTATION"};
    return {row("Vehicle.CurrentLocation.Latitude", -90, 90), row("Vehicle.CurrentLocation.Longitude", -180, 180),
            row("Vehicle.CurrentLocation.Heading", 0, 360), row("Vehicle.Speed", -100, 500), fix};
}
constexpr uint32_t Look = 200;    // ms, how often
constexpr uint32_t Ahead = 200;   // metres before a manoeuvre that its prompt is made
constexpr auto PromptLasts = std::chrono::seconds(10);
constexpr double Speed = 13.9;    // m/s, for the duration: 50 km/h
constexpr uint32_t Near = 20;     // metres from the end: there
constexpr int Driving = 5;        // km/h; slower, the heading says little
constexpr double LeftIt = 50;     // metres beside it: the way is left,
constexpr auto LeftFor = std::chrono::seconds(3);   // after this long,
constexpr double Since = 50;      // and as many metres from where the last way was asked for: a car that stands gets no new ones
constexpr uint32_t Back = 50;     // metres behind the furthest that it was: it has turned round, and drives the way backwards
constexpr double LeftThere = 100; // metres from where the car stood when it arrived: it has left, and arrived is over
constexpr double OnTheWay = 40;   // metres beside it, and still on it

// The tests' way: along the first road to the destination's longitude, then along the second to it.
Route legs(Point from, const system_navigation_NavPlace& to) {
    Route r;
    r.to = to;
    const Point end{to.latitude, to.longitude}, corner{from.latitude, to.longitude};
    r.points = {from};
    if (length(from, corner) > 1 && length(corner, end) > 1) r.points.push_back(corner);
    r.points.push_back(end);
    r.measure();
    if (r.points.size() == 3) {
        const auto [x1, y1] = metres(from, corner);
        const auto [x2, y2] = metres(corner, end);
        system_navigation_NavManoeuvre turn{};
        turn.turn = x1 * y2 - y1 * x2 > 0 ? system_navigation_NavTurn_NavTurn_NAV_LEFT : system_navigation_NavTurn_NavTurn_NAV_RIGHT;
        put(turn.road, y2 > 0 ? "Northway" : "Southway");
        turn.at_m = uint32_t(std::lround(r.along[1]));
        r.manoeuvres.push_back(turn);
        r.at_s.push_back(r.along[1] / Speed);
    }
    system_navigation_NavManoeuvre there{};
    there.turn = system_navigation_NavTurn_NavTurn_NAV_ARRIVE;
    put(there.road, to.name);
    there.at_m = r.metres;
    r.manoeuvres.push_back(there);
    r.at_s.push_back(r.metres / Speed);
    r.seconds = uint32_t(std::lround(r.metres / Speed));
    return r;
}

// How far along the route the point is: of the nearest point on its legs. Those about where it was come first: a road up
// a mountain comes by the same place more than once.
std::pair<uint32_t, double> along(const Route& r, Point p, double was) {  // and how far beside it
    double best = 1e18, where = 0;
    const auto look = [&](double from, double to) {
        for (size_t i = size_t(std::upper_bound(r.along.begin(), r.along.end(), from) - r.along.begin()); i < r.points.size(); ++i) {
            if (!i) continue;
            if (r.along[i - 1] > to) return;
            const auto [lx, ly] = metres(r.points[i - 1], r.points[i]);
            const auto [px, py] = metres(r.points[i - 1], p);
            const double leg = std::hypot(lx, ly), t = leg > 0 ? std::clamp((px * lx + py * ly) / (leg * leg), 0.0, 1.0) : 0;
            const double off = std::hypot(px - t * lx, py - t * ly);
            if (off < best) best = off, where = r.along[i - 1] + t * (r.along[i] - r.along[i - 1]);
        }
    };
    look(was - 100, was + 500);
    if (best > OnTheWay) look(-1, 1e18);
    return {uint32_t(std::lround(where)), best};
}

bool valid(const NavigationPluginState& s) { return s.fixed && Clock::now() < s.fixUntil; }
// A place to look at, asked for without a position: its route is made at the first one.
bool waits(const NavigationPluginState& s) { return s.preview.number && s.preview.manoeuvres.empty(); }
// With the vehicle's signals it is State Management's word, as it is now: no expiry, for the watch says at once what it does not know.
bool parked(const NavigationPluginState& s) { return s.judged ? s.judged->load() : s.parked && Clock::now() < s.parkedUntil; }
bool remote(const NavigationPluginState& s) { return s.remote && Clock::now() < s.remoteUntil; }
const system_navigation_NavManoeuvre* next(const NavigationPluginState& s) {
    for (const auto& m : s.route.manoeuvres)
        if (m.at_m > s.travelled) return &m;
    return nullptr;
}

const char* said(NavTurn t) {
    switch (t) {
        case system_navigation_NavTurn_NavTurn_NAV_LEFT: return "Turn left";
        case system_navigation_NavTurn_NavTurn_NAV_RIGHT: return "Turn right";
        case system_navigation_NavTurn_NavTurn_NAV_SLIGHT_LEFT: return "Keep left";
        case system_navigation_NavTurn_NavTurn_NAV_SLIGHT_RIGHT: return "Keep right";
        case system_navigation_NavTurn_NavTurn_NAV_SHARP_LEFT: return "Turn sharp left";
        case system_navigation_NavTurn_NavTurn_NAV_SHARP_RIGHT: return "Turn sharp right";
        case system_navigation_NavTurn_NavTurn_NAV_UTURN: return "Make a U-turn";
        case system_navigation_NavTurn_NavTurn_NAV_EXIT_LEFT: return "Take the exit on the left";
        case system_navigation_NavTurn_NavTurn_NAV_EXIT_RIGHT: return "Take the exit on the right";
        case system_navigation_NavTurn_NavTurn_NAV_MERGE: return "Merge";
        case system_navigation_NavTurn_NavTurn_NAV_ROUNDABOUT: return "Enter the roundabout";
        case system_navigation_NavTurn_NavTurn_NAV_FERRY: return "Take the ferry";
        case system_navigation_NavTurn_NavTurn_NAV_ARRIVE: return "Arrive";
        default: return "Go straight on";
    }
}

void plan(NavigationPluginState& s, const system_navigation_NavPlace& to, bool again);

// Of a valid fix alone: the progress, and the prompt of what comes within reach. An expired fix moves nothing.
void advance(NavigationPluginState& s) {
    if (!valid(s)) return;
    // Arrived lasts while the car is where it arrived. Driven away (a second drive of a replayed route, 1 Jan 2027), the
    // card and the page show the map again, one phase for both; nobody's guidance starts by itself. Measured from where
    // the car stood, not from the destination's own place: a house or a park may be far from the road that ends there.
    if (s.arrived && length(s.at, s.arrivedAt) > LeftThere) s.arrived = false;
    if (s.resume && !s.planning) return plan(s, system_navigation_NavPlace(*s.resume), true);
    if (waits(s) && !s.planning) plan(s, system_navigation_NavPlace(s.preview.to), false);
    if (!s.guiding) return;
    const auto [is, off] = along(s.route, s.at, s.travelled);
    const bool back = is + Back < s.furthest;
    if (off > LeftIt || back) {  // no progress and no prompt of a way that the car is not on, or drives backwards
        if (!s.beside) s.beside = Clock::now();
        // Who drives back has driven there: also near the place where the last way was asked for.
        if (!s.planning && Clock::now() - *s.beside >= LeftFor && (back || length(s.at, s.plannedFrom) > Since)) {
            s.beside = Clock::now();  // no way: asked again after as long
            plan(s, system_navigation_NavPlace(s.route.to), true);
        }
        return;
    }
    s.beside.reset();
    s.travelled = std::min(is, s.route.metres);
    s.furthest = std::max(s.furthest, s.travelled);
    if (s.route.metres - s.travelled <= Near) {
        s.arrived = true;
        s.arrivedAt = s.at;
        s.guiding = false;
        s.goesOn->keep("");
        s.prompts.clear();
        return;
    }
    for (uint32_t i = 0; i < s.route.manoeuvres.size(); ++i) {
        const auto& m = s.route.manoeuvres[i];
        if (m.at_m <= s.travelled || m.at_m - s.travelled > Ahead || !s.prompted.insert({s.routeRevision, i}).second) continue;
        Waiting w{};
        w.prompt.route_revision = s.routeRevision;
        w.prompt.number = i;
        w.prompt.turn = m.turn;
        w.prompt.in_m = m.at_m - s.travelled;
        put(w.prompt.words, std::string(said(m.turn)) + " in " + std::to_string((w.prompt.in_m + 5) / 10 * 10) + " metres" + (m.road[0] ? std::string(m.turn == system_navigation_NavTurn_NavTurn_NAV_ARRIVE ? ", at " : ", onto ") + m.road : ""));
        w.until = Clock::now() + PromptLasts;
        s.prompts.push_back(w);
    }
}

// What is not true any more goes: prompts of another route, of a lost fix, expired or passed.
void prune(NavigationPluginState& s) {
    const auto now = Clock::now();
    const bool fix = valid(s);
    s.prompts.erase(std::remove_if(s.prompts.begin(), s.prompts.end(), [&](const Waiting& w) {
        const bool stale = !s.guiding || w.prompt.route_revision != s.routeRevision || now >= w.until ||
                           s.route.manoeuvres[w.prompt.number].at_m <= s.travelled;
        // Of a lost fix alone, not said: when the fix is back and the manoeuvre still ahead, it is made again (VAL-IT33:
        // local guidance goes on). Stale for any other reason it is gone for good (AUD-T20: never said late).
        if (!fix && !stale) s.prompted.erase({w.prompt.route_revision, w.prompt.number});
        return stale || !fix;
    }), s.prompts.end());
}

void fill(NavigationState& m, const Route& r, const std::string& version) {
    m.preview = r.number;
    put(m.destination, r.to.id);
    put(m.destination_name, r.to.name);
    m.distance_m = r.metres;
    m.duration_s = r.seconds;
    put(m.data_version, version);
}

// From where it is to the end: the seconds between two manoeuvres are spread over their metres.
uint32_t remaining(const Route& r, uint32_t travelled) {
    double metres = 0, seconds = 0;
    for (size_t i = 0; i < r.manoeuvres.size(); ++i) {
        const double at = r.manoeuvres[i].at_m;
        if (at > travelled) {
            const double part = at > metres ? (travelled - metres) / (at - metres) : 1;
            return uint32_t(std::lround(std::max(0.0, r.seconds - seconds - part * (r.at_s[i] - seconds))));
        }
        metres = at, seconds = r.at_s[i];
    }
    return 0;
}

const system_navigation_NavPlace* destination(const NavigationPluginState& s) {
    return s.guiding || s.arrived ? &s.route.to : s.preview.number && !waits(s) ? &s.preview.to : nullptr;  // of the state; an offer has its own
}

system_navigation_NavPhase phase(const NavigationPluginState& s) {
    return s.guiding ? system_navigation_NavPhase_NavPhase_NAV_GUIDING : s.arrived ? system_navigation_NavPhase_NavPhase_NAV_ARRIVED
         : s.preview.number && !waits(s) ? system_navigation_NavPhase_NavPhase_NAV_PREVIEW : system_navigation_NavPhase_NavPhase_NAV_BROWSING;
}
const char* word(system_navigation_NavPhase p) {
    switch (p) {
        case system_navigation_NavPhase_NavPhase_NAV_BROWSING: return "NAV_BROWSING";
        case system_navigation_NavPhase_NavPhase_NAV_PREVIEW: return "NAV_PREVIEW";
        case system_navigation_NavPhase_NavPhase_NAV_GUIDING: return "NAV_GUIDING";
        case system_navigation_NavPhase_NavPhase_NAV_ARRIVED: return "NAV_ARRIVED";
        default: return "NAV_PHASE_UNKNOWN";
    }
}

NavigationState whole(const NavigationPluginState& s) {
    NavigationState m{};
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = s.revision;
    m.stamp.active = s.guiding;
    m.phase = phase(s);
    m.fix = !s.fixed ? system_navigation_NavFixState_NavFixState_NAV_FIX_NONE : valid(s) ? system_navigation_NavFixState_NavFixState_NAV_FIX_VALID
                                                                                        : system_navigation_NavFixState_NavFixState_NAV_FIX_EXPIRED;
    m.latitude = s.at.latitude;
    m.longitude = s.at.longitude;
    m.heading = s.heading;
    m.speed_kmh = s.speed;
    m.simulated = s.simulated;
    m.query = s.query;
    put(m.searched, s.searched);
    m.found = s.found;
    for (const auto& p : s.results)
        if (m.results_count < std::size(m.results)) m.results[m.results_count++] = p;
    if (s.guiding || s.arrived) {
        fill(m, s.route, s.version);
        m.route_revision = s.routeRevision;
        m.travelled_m = s.travelled;
        m.remaining_m = s.route.metres - s.travelled;
        m.remaining_s = remaining(s.route, s.travelled);
    } else if (s.preview.number && !waits(s)) fill(m, s.preview, s.version);
    else if (s.planning || s.problem) put(m.destination, s.asked.id), put(m.destination_name, s.asked.name);
    m.planning = s.planning;
    m.problem = s.problem;
    m.parked = parked(s);
    m.maps_change = s.mapsChange;
    put(m.maps, s.maps);
    m.places = s.placesRevision;
    if (const auto* to = destination(s)) {
        const auto* had = s.places->find(*to);
        if (had) put(m.kept, had->place.id);
        m.saved = had && had->saved;
    }
    if (s.preview.number) {
        m.has_offer = true;
        m.offer.number = s.preview.number;
        put(m.offer.destination_name, s.preview.to.name);
        m.offer.distance_m = s.preview.metres;
        m.offer.duration_s = s.preview.seconds;
        const auto* had = s.places->find(s.preview.to);
        if (had) put(m.offer.kept, had->place.id);
        m.offer.saved = had && had->saved;
    }
    if (const auto* n = s.guiding ? next(s) : nullptr) {
        m.has_next = true;
        m.next = *n;
        if (n != &s.route.manoeuvres.back()) m.has_after = true, m.after = n[1];
        if (remote(s) && valid(s)) {  // VAL-IT33: no cue of a place it does not know it is at; back with the fix
            m.remote = true;
            m.has_remote_cue = true;
            m.remote_cue = *n;
        }
    }
    return m;
}

// ---- For Nina: what was said is the word for the search and for the start. IVX's plugin specification, 8.11.

constexpr auto SaidFor = std::chrono::seconds(20);     // "To Turda, 30 kilometres, …" is not true for long,
constexpr auto AsksFor = std::chrono::seconds(90);     // but a question waits for its answer
constexpr auto Patience = milliseconds(1500);          // for the search and the way together; a longer way is told when it is there

bool told(const NavigationPluginState& s) { return s.wish.is && (s.wish.searching || s.wish.planning || Clock::now() < s.wish.until); }

void wish(NavigationPluginState& s, NavGo is, std::string say, std::vector<Target> choices = {}) {
    s.wish.is = is;
    s.wish.say = std::move(say);
    s.wish.choices = std::move(choices);
    s.wish.searching = s.wish.planning = false;
    s.wish.until = Clock::now() + (is == NAV_GO_STARTED || is == NAV_GO_OVERTAKEN ? SaidFor : AsksFor);
}
// A finger on the screen: whatever she was still at is not wanted any more, and what she asked is answered.
void byHand(NavigationPluginState& s) {
    if (s.wish.searching || s.wish.planning) {
        if (s.wish.searching && s.finder) s.finder->forget();
        wish(s, NAV_GO_OVERTAKEN, "Somebody chose something else on the screen meanwhile.");
    } else s.wish = {};
}

bool noMap(const NavigationPluginState& s) { return !s.finder || s.version.empty(); }

std::string byClock(uint32_t seconds) {
    const std::time_t then = std::time(nullptr) + seconds;
    std::tm at{};
    char out[8];
    localtime_r(&then, &at);
    std::strftime(out, sizeof out, "%H:%M", &at);
    return out;
}
std::string named(const system_navigation_NavPlace& p) { return p.where[0] && std::strcmp(p.where, p.name) ? std::string(p.name) + ", " + p.where : p.name; }

NavTrip trip(const NavigationPluginState& s) {
    NavTrip m{};
    m.has_stamp = true;
    put(m.stamp.start, s.start);
    m.stamp.revision = s.revision;
    m.stamp.active = s.guiding;
    m.phase = phase(s);
    m.able = noMap(s) ? NAV_NO_MAP : valid(s) ? NAV_READY : NAV_NO_POSITION;
    if (told(s)) {
        m.go = s.wish.is;
        put(m.say, s.wish.say);
        for (const auto& c : s.wish.choices) {
            if (m.choices_count == std::size(m.choices)) break;
            auto& one = m.choices[m.choices_count++];
            one.choice = m.choices_count;
            put(one.name, c.place.name);
            put(one.where, c.place.where);
            if (c.away >= 0) put(one.away, distance(c.away));
        }
    }
    if (s.guiding || s.arrived) put(m.destination, s.route.to.name), put(m.where, s.route.to.where);
    if (s.guiding) {
        const uint32_t seconds = remaining(s.route, s.travelled), left = s.route.metres - s.travelled;
        put(m.left, distance(left));
        put(m.time_left, duration(seconds));
        put(m.arrives, byClock(seconds));
        if (const auto* n = next(s); n && valid(s))
            put(m.next_turn, std::string(said(n->turn)) + " in " + distance(n->at_m - s.travelled) + (n->road[0] ? std::string(n->turn == NAV_ARRIVE ? ", at " : ", onto ") + n->road : ""));
    }
    for (const auto& n : s.named->all())
        if (m.saved_count < std::size(m.saved)) put(m.saved[m.saved_count++], n.name);
    if (const auto* last = s.named->last(s.guiding || s.arrived ? &s.route.to : nullptr)) put(m.last, named(*last));
    return m;
}
// What she is told of without asking: all of it but the next turn and the metres, which she reads when somebody wants to know.
std::string knows(NavTrip m) {
    m.stamp = {}, m.has_stamp = false;
    m.next_turn[0] = m.left[0] = '\0';
    std::string out(system_navigation_NavTrip_size, '\0');
    pb_ostream_t to = pb_ostream_from_buffer(reinterpret_cast<pb_byte_t*>(out.data()), out.size());
    pb_encode(&to, system_navigation_NavTrip_fields, &m);
    out.resize(to.bytes_written);
    return out;
}

void arm(NavigationPlugin& node, NavigationPluginState& s) {  // at the next moment that changes what is true
    auto when = Clock::time_point::max();
    if (valid(s)) when = std::min(when, s.fixUntil);
    if (remote(s)) when = std::min(when, s.remoteUntil);
    if (!s.judged && parked(s)) when = std::min(when, s.parkedUntil);
    for (const auto& w : s.prompts) when = std::min(when, w.until);
    if (told(s)) when = std::min(when, s.wish.until);
    if (when >= s.checkAt) return;  // one comes before that, and looks again
    s.checkAt = when;
    const auto ms = std::chrono::duration_cast<milliseconds>(when - Clock::now()).count();
    rt::process_timers().send_after(uint32_t(std::max<long long>(1, ms + 1)), node, "check");
}

bool chooseMap(NavigationPlugin& node, NavigationPluginState& s);

void tell(NavigationPlugin& node, NavigationPluginState& s) {
    if (chooseMap(node, s)) rt::post_info(node, "maps");                     // a way that held it to the one before is over
    prune(s);
    if (const auto is = phase(s); is != s.phase) s.phase = is, node.log().info(word(is));   // its name alone: never where to, or where it is
    ++s.revision;
    node.broadcast_events_navigation_state(whole(s));
    if (const auto is = knows(trip(s)); is != s.ninaKnows && s.nina) s.ninaKnows = is, s.nina->changed(s.revision);
    arm(node, s);
}

// Where the car is now. A fix that the receiver itself calls none is lost at once, though a place is still said.
void look(NavigationPlugin& node, NavigationPluginState& s) {
    const auto is = s.car->now();
    const auto whole = [&](Signal i) { return is[i] ? int(std::lround(is[i]->exact)) : -1; };
    if (!is[Latitude] || !is[Longitude] || (is[Fix] && *is[Fix] == 0)) {
        if (!valid(s)) return;
        s.fixUntil = Clock::now();
        s.speed = -1;
        return tell(node, s);
    }
    const Point at{is[Latitude]->exact, is[Longitude]->exact};
    const int heading = is[Heading] ? whole(Heading) % 360 : s.heading, speed = is[Speed_] ? std::abs(whole(Speed_)) : -1;
    const bool same = valid(s) && at.latitude == s.at.latitude && at.longitude == s.at.longitude && heading == s.heading && speed == s.speed;
    s.fixed = true;
    s.fixUntil = Clock::time_point::max();  // until it is seen to be lost
    s.at = at, s.heading = heading, s.speed = speed;
    if (same) return;
    if (chooseMap(node, s)) rt::post_info(node, "maps");                     // before a way is asked for on the wrong one
    advance(s);
    tell(node, s);
}

NavigationAnswer answer(PluginReason reason, NavigationPlugin& node, NavigationPluginState& s) {
    if (reason == PLUGIN_OK) tell(node, s);
    NavigationAnswer m{};
    m.reason = reason;
    m.has_state = true;
    m.state = whole(s);
    return m;
}

// A way was found, or not. What was there stays until then, and also when there is none.
void planned(NavigationPluginState& s, Planned p) {
    s.planning = false;
    s.problem = p.problem;
    const bool resumed = s.again && s.resume;
    if (resumed) s.resume.reset();
    if (p.problem) {
        if (!s.again && waits(s)) s.preview = {};  // no route to it from here either: said, and not asked again at each position
        return;
    }
    p.route.number = ++s.routes;
    if (!s.again) {
        s.preview = std::move(p.route);
        return;
    }
    s.route = std::move(p.route);
    s.beside.reset();
    if (resumed) {
        s.guiding = true;
        s.arrived = false;
        s.goesOn->keep(written(s.route.to));
        s.goesOn->held();
    }
    ++s.routeRevision;
    s.travelled = s.furthest = 0;
    advance(s);
}

void plan(NavigationPluginState& s, const system_navigation_NavPlace& to, bool again) {
    s.asked = to;
    s.again = again;
    if (again) s.plannedFrom = s.at;
    s.planning = true;
    s.problem = system_navigation_NavProblem_NavProblem_NAV_NO_PROBLEM;
    ++s.ticket;
    if (s.planner) s.planner->ask(s.ticket, {s.at, s.speed >= Driving ? s.heading : -1, to});
    else planned(s, {s.problem, legs(s.at, to)});
}

// Google's encoded polyline, 6 digits: https://developers.google.com/maps/documentation/utilities/polylinealgorithm
void encode(std::string& to, double from, double at) {
    int64_t v = std::llround(at * 1e6) - std::llround(from * 1e6);
    uint64_t left = v < 0 ? ~(uint64_t(v) << 1) : uint64_t(v) << 1;
    for (; left >= 0x20; left >>= 5) to += char((0x20 | (left & 0x1f)) + 63);
    to += char(left + 63);
}

// After each change of the kept places.
void placed(NavigationPlugin& node, NavigationPluginState& s) {
    ++s.placesRevision;
    if (!s.places->written() || !s.named->written()) node.log().warn("the kept places cannot be written: they are gone with this process");
}

void setOut(NavigationPlugin& node, NavigationPluginState& s) {
    s.route = s.preview;
    s.preview = {};
    s.guiding = true;
    s.arrived = false;
    s.resume.reset();
    s.beside.reset();
    s.plannedFrom = s.at;
    if (s.again) {  // a new way to where it was guided to until now is not wanted any more
        s.planning = false;
        ++s.ticket;
        if (s.planner) s.planner->forget();
    }
    ++s.routeRevision;
    s.travelled = s.furthest = 0;
    s.prompts.clear();
    if (!s.goesOn->keep("") || !s.goesOn->keep(written(s.route.to))) node.log().warn("guidance would not go on after a crash: its file cannot be written");
    s.places->went(s.route.to);
    s.named->went(s.route.to);
    placed(node, s);
    advance(s);
}

void giveUp(NavigationPluginState& s) {
    s.guiding = s.arrived = s.planning = false;
    s.resume.reset();
    s.goesOn->keep("");
    s.problem = system_navigation_NavProblem_NavProblem_NAV_NO_PROBLEM;
    ++s.ticket;
    if (s.planner) s.planner->forget();
    s.preview = s.route = {};
    s.prompts.clear();
}

// ---- Nina's part goes on: found, then planned, then started.

void goTo(NavigationPluginState& s, Target to) {
    if (to.settlement && to.place.where[0]) put(to.place.where, "near " + std::string(to.place.where));      // "Poiana, near Timișoara"
    s.wish.first = houseNote(to, s.wish.number);
    if (s.guiding && std::string_view(s.route.to.name) != to.place.name) s.wish.first += (s.wish.first.empty() ? "" : " ") + ("Instead of " + named(s.route.to) + ":");
    s.wish.is = NAV_GO_LOOKING;
    s.wish.say.clear(), s.wish.choices.clear();
    s.wish.searching = false, s.wish.planning = true;
    s.preview = {};
    plan(s, to.place, false);
}

void saveAs(NavigationPlugin& node, NavigationPluginState& s, const std::string& name, const system_navigation_NavPlace& place, const std::string& note = {}) {
    if (!s.places->save(place, true) || !s.named->save(name, place)) return wish(s, NAV_GO_NOTHING, "There are as many saved places as there can be. One of them has to be forgotten first.");
    placed(node, s);
    wish(s, NAV_GO_NONE, "");
    s.wish.first = (note.empty() ? "" : note + " ") + "Saved as " + name + ": " + named(place) + ".";
}

// What the finder or the planner has of it. False: nothing new.
bool wished(NavigationPlugin& node, NavigationPluginState& s) {
    bool news = false;
    if (s.wish.searching && s.finder) {
        auto done = s.finder->take();
        if (!done || done->first != s.wishes) return false;
        news = true;
        const Where& w = done->second;
        s.wish.searching = false;
        s.wish.number = w.number;
        if (w.is == Where::Is::Clear) {
            if (s.wish.save.empty()) goTo(s, w.found[0]);
            else saveAs(node, s, s.wish.save, w.found[0].place, houseNote(w.found[0], w.number));
        } else if (w.is == Where::Is::Nothing) wish(s, NAV_GO_NOTHING, "No place was said. Where to?");
        else wish(s, w.is == Where::Is::NoTown || w.is == Where::Is::NotThere ? NAV_GO_NOT_FOUND : NAV_GO_WHICH, question(w), w.found);
    }
    if (s.wish.planning && !s.planning) {
        news = true;
        if (s.problem || !s.preview.number || waits(s)) {
            const std::string to = named(s.asked);
            const bool none = std::exchange(s.problem, system_navigation_NavProblem_NavProblem_NAV_NO_PROBLEM) == system_navigation_NavProblem_NavProblem_NAV_NO_ROUTING;      // she says it; the screen stays as it is
            wish(s, NAV_GO_NO_WAY, (none ? "This car's map has names and no roads, so it can't guide to " : "I find no road from here to ") + to + (s.guiding ? ". The way to " + named(s.route.to) + " goes on." : "."));
        } else {
            const std::string say = (s.wish.first.empty() ? "" : s.wish.first + " ") + "To " + named(s.preview.to) + ": " + distance(s.preview.metres) + ", about " +
                                    duration(s.preview.seconds) + ", there at " + byClock(s.preview.seconds) + ".";
            setOut(node, s);
            wish(s, NAV_GO_STARTED, say);
        }
    }
    return news;
}

// As long as a person waits for a word; what takes longer comes as what became of it.
void hurry(NavigationPlugin& node, NavigationPluginState& s) {
    const auto end = Clock::now() + Patience;
    const auto left = [&] { return std::max(milliseconds(0), std::chrono::duration_cast<milliseconds>(end - Clock::now())); };
    if (s.wish.searching && s.finder->await(left())) wished(node, s);
    if (s.wish.planning && s.planning && s.planner && s.planner->await(left()))
        if (auto done = s.planner->take(); done && done->first == s.ticket) planned(s, std::move(done->second));
    wished(node, s);
}

NavTripAnswer tripAnswer(PluginReason reason, NavigationPlugin& node, NavigationPluginState& s) {
    tell(node, s);
    NavTripAnswer m{};
    m.reason = reason;
    m.has_state = true;
    m.state = trip(s);
    return m;
}

template <size_t N, size_t M, size_t K, size_t L> Whither whither(const NavigationPluginState& s, const char (&place)[N], const char (&street)[M], const char (&number)[K], const char (&town)[L]) {
    Whither w;
    w.place = place, w.street = street, w.number = number, w.town = town;
    if (valid(s)) w.here = s.at;
    if (s.guiding) w.destination = Point{s.route.to.latitude, s.route.to.longitude};
    return w;
}
void search(NavigationPluginState& s, Whither w, std::string save) {
    s.wish = {};
    s.wish.is = NAV_GO_LOOKING;
    s.wish.save = std::move(save);
    s.wish.searching = true;
    s.finder->ask(++s.wishes, std::move(w));
}
constexpr const char* NoMap = "There is no map on this car yet. One can be loaded in Settings, under Plugins, Navigation, Maps.";
constexpr const char* NoPosition = "It isn't known where the car is right now, so no way can be worked out. It can as soon as the car has its position again.";

// ---- The maps by region.

uint32_t mb(uint64_t bytes) { return uint32_t(std::min<uint64_t>((bytes + (1u << 20) - 1) >> 20, UINT32_MAX)); }

// The search of the map that is open: one that was loaded alone, where it fits, else the map's own.
void openSearch(NavigationPlugin& node, NavigationPluginState& s) {
    const auto map = std::find_if(s.mapsHere.begin(), s.mapsHere.end(), [&](const auto& m) { return m.path == s.mapPath; });
    const auto* alone = map == s.mapsHere.end() ? nullptr : Maps::searchFor(s.searchesHere, *map);
    const std::string path = alone ? alone->path : s.mapPath;
    if (s.finder && path == s.searchPath) return;
    s.searchPath = path;
    using Found = std::vector<system_navigation_NavPlace>;
    s.searcher = std::make_unique<Worker<Wanted, Found>>(
        [search = std::shared_ptr(bundleSearch(path))](const auto& wanted, const auto& given_up) { return search->find(wanted, given_up); },
        [&node] { rt::post_info(node, "searched"); });
    s.finder = std::make_unique<Worker<Whither, Where>>(
        [finder = std::shared_ptr(bundleFinder(path))](const auto& wish, const auto& given_up) { return finder->where(wish, given_up); },
        [&node] { rt::post_info(node, "wished"); });
    s.sought.clear(), s.seeking.clear();
    s.seeker = std::make_unique<Worker<Whither, Where>>(
        [finder = std::shared_ptr(bundleFinder(path))](const auto& wish, const auto& given_up) { return finder->where(wish, given_up); }, [] {});
    if (s.wish.searching) wish(s, NAV_GO_OVERTAKEN, "The map was changed meanwhile. Ask again.");
    if (s.query && !s.found) s.searcher->ask(s.query, {s.searched, valid(s) ? std::optional(s.at) : std::nullopt});
}

// The ways and the search of the map in this folder, in place of those of another.
void openMap(NavigationPlugin& node, NavigationPluginState& s, const std::string& path) {
    s.mapPath = path;
    s.version.clear(), s.maps.clear();
    std::getline(std::ifstream(path + "/version"), s.version);
    if (std::ifstream(path + "/tiles.pmtiles") && path.size() < sizeof NavigationState{}.maps) s.maps = path;
    s.planner = std::make_unique<Worker<NavigationPluginState::Trip, Planned>>(
        [router = std::shared_ptr(valhallaRouter(path))](const auto& trip, const auto& given_up) { return router->plan(trip.from, trip.heading, trip.to, given_up); },
        [&node] { rt::post_info(node, "planned"); });
    if (s.planning) s.planner->ask(s.ticket, {s.at, s.speed >= Driving ? s.heading : -1, s.asked});  // what was asked of the one before
    s.searchPath.clear();
    openSearch(node, s);
}

bool onMap(const NavigationPluginState& s) { return s.guiding || s.planning || s.preview.number; }  // a way is looked at or driven on it

// Which map it is: that of where the car is, of several there the chosen one, then the disk's; elsewhere the chosen one, then the disk's, then any. Not
// while a way is looked at or driven: its numbers and names are that map's. True: it is another now.
bool chooseMap(NavigationPlugin& node, NavigationPluginState& s) {
    if (!s.store) return false;
    const auto there = [&](const std::string& path) { return std::any_of(s.mapsHere.begin(), s.mapsHere.end(), [&](const auto& m) { return m.path == path; }); };
    if (onMap(s) && there(s.mapPath)) return false;
    const auto chosen = s.store->chosen();
    const MapHere* best = nullptr;
    int most = -1;
    for (const auto& m : s.mapsHere) {  // the disk's is the first of them
        const int is = (valid(s) && m.has(s.at) ? 2 : 0) + (m.path == chosen ? 1 : 0);
        const bool newer = is == most && !best->disk && best->region == m.region;  // of one region the last: they are sorted
        if (is > most || newer) most = is, best = &m;
    }
    const std::string path = best ? best->path : s.disk;  // none: what says that there is none
    if (path == s.mapPath) return false;
    openMap(node, s, path);
    return true;
}

// Something of them is another: seen again, and an older one of the same region goes, once nobody is on it.
void seeMaps(NavigationPlugin& node, NavigationPluginState& s) {
    s.mapsHere = s.store->here(), s.searchesHere = s.store->searches();
    chooseMap(node, s);
    openSearch(node, s);
    const auto chosen = s.store->chosen();
    for (const auto& old : s.mapsHere) {
        if (old.disk || old.path == s.mapPath) continue;
        const bool newer = std::any_of(s.mapsHere.begin(), s.mapsHere.end(), [&](const auto& m) { return !m.disk && m.region == old.region && m.version > old.version; });
        if (!newer || !s.store->remove(old)) continue;
        s.mapsHere = s.store->here(), s.searchesHere = s.store->searches();
        break;  // one at a time: the list is another now, and the store's word brings us here again
    }
    ++s.mapsChange;
}

NavMaps mapsNow(const NavigationPluginState& s) {
    NavMaps m{};
    m.change = s.mapsChange;
    if (!s.store) return m;
    const auto now = s.store->now();
    const auto chosen = s.store->chosen();
    const auto load = now.loading && !now.loading->part ? now.loading : std::nullopt, alone = now.loading && now.loading->part ? now.loading : std::nullopt;
    const auto add = [&](const std::string& region, const std::string& version) -> system_navigation_NavMap* {
        if (m.map_count == std::size(m.map)) return nullptr;
        auto& one = m.map[m.map_count++];
        const auto* offer = now.index.find(region);
        std::string name = region;
        name[0] = char(std::toupper(static_cast<unsigned char>(name[0])));
        put(one.region, region);
        put(one.name, load && load->region == region ? load->name : offer ? offer->name : name);
        put(one.version, version);
        put(one.attribution, offer && !offer->attribution.empty() ? offer->attribution : "© OpenMapTiles © OpenStreetMap contributors");
        return &one;
    };
    const auto loads = [](system_navigation_NavMap& one, const std::optional<Maps::Loading>& load) {
        one.is = load->checking ? NAV_MAP_CHECKING : load->going ? NAV_MAP_LOADING : NAV_MAP_STOPPED;
        one.percent = uint32_t(std::min<uint64_t>(100, load->size ? load->taken * 100 / load->size : 0));
    };
    std::vector<std::string> own;
    for (const auto& here : s.mapsHere) {
        auto* one = add(here.region, here.version);
        if (!one) break;
        one->is = here.disk ? NAV_MAP_ON_DISK : NAV_MAP_HERE;
        one->size_mb = mb(here.size);
        one->shown = here.path == s.mapPath;
        one->chosen = here.path == chosen;
        if (const auto* its = Maps::searchFor(s.searchesHere, here)) put(one->search, its->version);
        const auto* offer = now.index.find(here.region);
        if (offer && offer->version > here.version) put(one->newer, offer->version);
        if (here.disk) continue;
        own.push_back(here.region);
        if (load && load->region == here.region) loads(*one, load), put(one->newer, load->version);
    }
    const auto has = [&](const std::string& region) { return std::find(own.begin(), own.end(), region) != own.end(); };
    if (load && !has(load->region))
        if (auto* one = add(load->region, load->version)) loads(*one, load), one->size_mb = mb(load->size);
    for (const auto& offer : now.index.maps) {
        if (has(offer.region) || (load && load->region == offer.region)) continue;
        if (std::any_of(s.mapsHere.begin(), s.mapsHere.end(), [&](const auto& here) { return here.region == offer.region && here.version >= offer.version; })) continue;
        if (auto* one = add(offer.region, offer.version)) one->is = NAV_MAP_OFFERED, one->size_mb = mb(offer.size);
    }
    // A search alone: only for a map that is here, and only a newer one than that has.
    for (const auto& offer : now.index.searches) {
        if (alone && alone->region == offer.region) continue;
        const bool wanted = std::any_of(s.mapsHere.begin(), s.mapsHere.end(), [&](const auto& here) {
            const auto* its = Maps::searchFor(s.searchesHere, here);
            return SearchHere{offer.region, offer.version, "", offer.fits, 0}.fit(here) && offer.version > (its ? its->version : here.version);
        });
        if (auto* one = wanted ? add(offer.region, offer.version) : nullptr) one->part = true, one->is = NAV_MAP_OFFERED, one->size_mb = mb(offer.size);
    }
    if (alone)
        if (auto* one = add(alone->region, alone->version)) one->part = true, loads(*one, alone), one->size_mb = mb(alone->size);
    m.looking = now.looking;
    m.listed = now.index.number > 0;
    put(m.list_until, now.index.valid_until);
    switch (now.why) {
        case Maps::Why::None: m.problem = NAV_MAPS_NO_PROBLEM; break;
        case Maps::Why::NoFolder: m.problem = NAV_MAPS_NO_FOLDER; break;
        case Maps::Why::NoServer: m.problem = NAV_MAPS_NO_SERVER; break;
        case Maps::Why::NotReached: m.problem = NAV_MAPS_NOT_REACHED; break;
        case Maps::Why::Refused: m.problem = NAV_MAPS_REFUSED; break;
        case Maps::Why::Ended: m.problem = NAV_MAPS_ENDED; break;
        case Maps::Why::NoRoom: m.problem = NAV_MAPS_NO_ROOM; break;
        case Maps::Why::Broken: m.problem = NAV_MAPS_BROKEN; break;
        case Maps::Why::NotThere: m.problem = NAV_MAPS_NOT_THERE; break;
        case Maps::Why::NotWritten: m.problem = NAV_MAPS_NOT_WRITTEN; break;
        case Maps::Why::Guiding: m.problem = NAV_MAPS_GUIDING; break;
        case Maps::Why::NoFit: m.problem = NAV_MAPS_NO_FIT; break;
    }
    if (!now.folder && !m.problem) m.problem = NAV_MAPS_NO_FOLDER;
    put(m.problem_region, now.region), m.problem_part = now.part;
    m.needs_mb = mb(now.needs), m.has_mb = uint32_t(std::min<uint64_t>(now.has >> 20, UINT32_MAX));
    return m;
}

NavMapsAnswer mapsAnswer(PluginReason reason, NavigationPlugin& node, NavigationPluginState& s) {
    if (reason == PLUGIN_OK) ++s.mapsChange, tell(node, s);
    NavMapsAnswer m{};
    m.reason = reason;
    m.has_maps = true;
    m.maps = mapsNow(s);
    return m;
}

bool range(double v, double most) { return std::isfinite(v) && v >= -most && v <= most; }

}  // namespace

void NavigationPlugin::init(NavigationPluginState& s) {
    s.start = ivx::plugin::newStart();
    s.places = std::make_unique<KeptPlaces>(ivx::plugin::folder(ivx::plugin::Folder::State, "navigation") + "/places");
    s.named = std::make_unique<NamedPlaces>(ivx::plugin::folder(ivx::plugin::Folder::State, "navigation") + "/names");
    s.goesOn = std::make_unique<ivx::plugin::Kept>("navigation", 120);    // started anew during a drive, and not turned on again later
    if (system_navigation_NavPlace to{}; read(s.goesOn->before(), to)) s.resume = to;
    pg_watch<NavigationState>([this] { rt::post_info(*this, "listeners"); });
    const auto params = rt::get_config().node(kNodeName);
    if (params.boolean("stand_ins", false)) s.version = "stand-in 1";
    else {
        s.disk = params.str("maps");
        Maps::Places places;
        places.disk = s.disk;
        places.own = params.str("own_maps", places.own);
        places.depot = params.str("maps_depot", places.depot);
        places.market = params.str("maps_market", places.market);
        places.trust = params.str("maps_trust", places.trust);
        places.tool = params.str("maps_tool", places.tool);
        places.free = uint64_t(params.u32("maps_free_mb", 1024)) << 20;
        places.reads = searchable;
        places.again = int(std::clamp(params.u32("maps_again_ms", 5000), 10u, 60000u));
        s.store = std::make_unique<Maps>(places, [this] { rt::post_info(*this, "maps"); }, [this](bool well, const std::string& line) { well ? log().info(line) : log().warn(line); });
        s.mapsHere = s.store->here(), s.searchesHere = s.store->searches();
        if (!chooseMap(*this, s)) openMap(*this, s, s.disk);
    }
    const auto set = [](const char* name) { const char* value = std::getenv(name); return std::string(value ? value : ""); };
    if (const auto address = set("IVX_VEHICLE_BROKER"); !address.empty()) {
        s.simulated = set("IVX_VEHICLE_KIND") != "vehicle";
        s.car = std::make_unique<ivx::vehicle::Broker>(
            ivx::vehicle::Broker::To{address, set("IVX_VEHICLE_BROKER_CA"), set("IVX_VEHICLE_BROKER_NAME"), set("IVX_VEHICLE_BROKER_TOKEN"), ""},
            signals(), [this](const std::string& words) { log().info(words.c_str()); });  // of the connection, never a value
        rt::post_info(*this, "car");
        // The one judge of parked is Theia's State Management (ivx-hmi vehicle/README.md), asked twice a second. No answer, and any
        // state that says nothing of the car, is not parked. The stand-in's word, `Car`, is refused here.
        s.judged = std::make_shared<std::atomic<bool>>(false);
        s.watch = std::make_unique<ivx::CarWatch>([this, judged = s.judged](ivx::CarState now) {
            const bool is = now == ivx::CarState::Parked;
            if (judged->exchange(is) != is) rt::post_info(*this, "parked");
        });
    }
    const ivx::plugin::Identity me{tipc_instance(), "navigation", s.start, "0.4.10", ivx::plugin::Model};
    s.attach = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core, me);
    s.nina = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Nina, me);
}

void NavigationPlugin::handle_info(const char* info, NavigationPluginState& s) {
    const std::string_view what = info;
    if (what == "listeners") broadcast_events_navigation_state(whole(s));
    if (what == "maps") {
        seeMaps(*this, s);
        tell(*this, s);
    }
    if (what == "planned") {
        auto done = s.planner->take();
        if (!done || done->first != s.ticket || !s.planning) return;
        planned(s, std::move(done->second));
        wished(*this, s);
        tell(*this, s);
    }
    if (what == "wished" && wished(*this, s)) tell(*this, s);
    if (what == "searched") {
        auto done = s.searcher->take();
        if (!done || done->first != s.query || s.found) return;
        s.results = std::move(done->second);
        s.found = true;
        tell(*this, s);
    }
    if (what == "parked") tell(*this, s);
    if (what == "car") {
        look(*this, s);
        rt::process_timers().send_after(Look, *this, "car");
    }
    if (what == "check" && Clock::now() >= s.checkAt) {  // a fix, a remote cue or a prompt may have expired
        s.checkAt = Clock::time_point::max();
        tell(*this, s);
    }
}

NavigationState NavigationPlugin::handle_call(const NavigationNow&, NavigationPluginState& s) {
    prune(s);
    return whole(s);
}

NavPromptAnswer NavigationPlugin::handle_call(const NavPromptNext&, NavigationPluginState& s) {
    prune(s);  // checked again now, however long the focus took
    NavPromptAnswer m{};
    m.reason = s.prompts.empty() ? PLUGIN_NO_SUCH : PLUGIN_OK;
    if (!s.prompts.empty()) {
        m.has_prompt = true;
        m.prompt = s.prompts.front().prompt;
        s.prompts.erase(s.prompts.begin());
    }
    return m;
}

NavigationAnswer NavigationPlugin::handle_call(const NavFix& m, NavigationPluginState& s) {
    if (!range(m.latitude, 90) || !range(m.longitude, 180) || !m.lasts_ms || m.lasts_ms > 60000) return answer(PLUGIN_INVALID, *this, s);
    if (s.car) return answer(PLUGIN_REFUSED, *this, s);
    s.fixed = true;
    s.at = {m.latitude, m.longitude};
    s.heading = range(m.heading, 360) ? (int(std::lround(m.heading)) + 360) % 360 : -1;
    s.fixUntil = Clock::now() + milliseconds(m.lasts_ms);
    advance(s);
    return answer(PLUGIN_OK, *this, s);
}

NavRoutePart NavigationPlugin::handle_call(const NavRouteAsk& m, NavigationPluginState& s) {
    NavRoutePart part{};
    const Route& r = m.number == s.route.number ? s.route : s.preview;
    part.reason = !m.number || r.number != m.number ? PLUGIN_NO_SUCH : m.from >= r.points.size() ? PLUGIN_INVALID : PLUGIN_OK;
    if (part.reason != PLUGIN_OK) return part;
    part.points = uint32_t(r.points.size());
    std::string shape;
    Point last;
    for (size_t i = m.from; i < r.points.size(); ++i) {
        encode(shape, last.latitude, r.points[i].latitude);
        encode(shape, last.longitude, r.points[i].longitude);
        if (shape.size() >= sizeof part.shape) break;
        put(part.shape, shape);
        last = r.points[i];
        ++part.count;
    }
    return part;
}

NavigationAnswer NavigationPlugin::handle_call(const NavCar& m, NavigationPluginState& s) {
    if (!m.lasts_ms || m.lasts_ms > 60000) return answer(PLUGIN_INVALID, *this, s);
    if (s.car) return answer(PLUGIN_REFUSED, *this, s);  // as Fix: a unit with the vehicle's signals has State Management, and no stand-in
    s.parked = m.parked;
    s.parkedUntil = Clock::now() + milliseconds(m.lasts_ms);
    return answer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavSearch& m, NavigationPluginState& s) {
    if (!m.query[0]) return answer(PLUGIN_INVALID, *this, s);
    ++s.query;  // what was asked before is not the question any more
    s.searched = m.query;
    s.found = false;
    s.results.clear();
    if (s.searcher) s.searcher->ask(s.query, {s.searched, valid(s) ? std::optional(s.at) : std::nullopt});
    return answer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavSearchDone& m, NavigationPluginState& s) {
    if (s.searcher || m.query != s.query || s.found) return answer(PLUGIN_REFUSED, *this, s);  // late, of a question overtaken
    std::string asked = s.searched;
    for (auto& c : asked) c = char(std::tolower(static_cast<unsigned char>(c)));
    for (const auto& k : Places) {
        std::string name = k.name;
        for (auto& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (name.find(asked) == std::string::npos) continue;
        system_navigation_NavPlace p{};
        put(p.id, k.id);
        put(p.name, k.name);
        p.latitude = k.latitude;
        p.longitude = k.longitude;
        s.results.push_back(p);
    }
    s.found = true;
    return answer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavPreviewAsk& m, NavigationPluginState& s) {
    const auto p = std::find_if(s.results.begin(), s.results.end(), [&](const auto& one) { return std::string_view(one.id) == m.place; });
    const auto* kept = s.places->find(m.place);
    if (!kept && (!s.found || p == s.results.end())) return answer(PLUGIN_NO_SUCH, *this, s);  // of the current search, or kept
    const system_navigation_NavPlace to = kept ? kept->place : *p;
    byHand(s);
    s.preview = {};
    s.arrived = false;
    if (!valid(s)) {  // no origin: the place itself, which can be kept; a way that was asked for before is not wanted any more
        s.preview.to = to;
        s.preview.number = ++s.routes;
        if (!s.again) {
            s.planning = false;
            ++s.ticket;
            if (s.planner) s.planner->forget();
        }
        s.problem = system_navigation_NavProblem_NavProblem_NAV_NO_PROBLEM;
        return answer(PLUGIN_OK, *this, s);
    }
    plan(s, to, false);
    return answer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavStart& m, NavigationPluginState& s) {
    if (!m.preview || m.preview != s.preview.number) return answer(PLUGIN_NO_SUCH, *this, s);
    if (waits(s)) return answer(PLUGIN_REFUSED, *this, s);
    byHand(s);
    setOut(*this, s);
    return answer(PLUGIN_OK, *this, s);
}

NavPlaces NavigationPlugin::handle_call(const NavPlacesAsk&, NavigationPluginState& s) {
    NavPlaces m{};
    m.places = s.placesRevision;
    for (const auto& k : s.places->all()) {
        if (m.kept_count == std::size(m.kept)) break;
        auto& one = m.kept[m.kept_count++];
        one.has_place = true;
        one.place = k.place;
        one.saved = k.saved;
    }
    return m;
}

// What stands behind an id that somebody has of this state: its name, its town and how far it is, and nothing more.
NavPlaceIs NavigationPlugin::handle_call(const NavPlaceAsk& m, NavigationPluginState& s) {
    NavPlaceIs is{};
    is.reason = PLUGIN_NO_SUCH;
    const system_navigation_NavPlace* at = nullptr;
    const auto look = [&](const system_navigation_NavPlace& p) { if (!at && m.place[0] && !std::strcmp(p.id, m.place)) at = &p; };
    if (s.preview.number) look(s.preview.to);
    if (s.guiding || s.arrived) look(s.route.to);
    for (const auto& p : s.results) look(p);
    for (const auto& c : s.wish.choices) look(c.place);
    if (const auto* kept = s.places->find(m.place)) look(kept->place);
    if (!at) return is;
    is.reason = PLUGIN_OK;
    put(is.id, at->id), put(is.name, at->name), put(is.where, at->where);
    if (valid(s)) put(is.away, distance(length(s.at, {at->latitude, at->longitude})));
    return is;
}

NavMaps NavigationPlugin::handle_call(const NavMapsAsk&, NavigationPluginState& s) { return mapsNow(s); }

NavMapsAnswer NavigationPlugin::handle_call(const NavMapsLook&, NavigationPluginState& s) {
    return mapsAnswer(s.store && s.store->look() ? PLUGIN_OK : PLUGIN_REFUSED, *this, s);
}

NavMapsAnswer NavigationPlugin::handle_call(const NavMapLoad& m, NavigationPluginState& s) {
    return mapsAnswer(s.store && s.store->load(m.region, m.part) ? PLUGIN_OK : PLUGIN_REFUSED, *this, s);
}

NavMapsAnswer NavigationPlugin::handle_call(const NavMapStop&, NavigationPluginState& s) {
    return mapsAnswer(s.store && s.store->stop() ? PLUGIN_OK : PLUGIN_REFUSED, *this, s);
}

NavMapsAnswer NavigationPlugin::handle_call(const NavMapRemove& m, NavigationPluginState& s) {
    if (!s.store) return mapsAnswer(PLUGIN_REFUSED, *this, s);
    if (s.store->drop(m.region, m.part)) return mapsAnswer(PLUGIN_OK, *this, s);     // first what came of a part, and the map itself at the next word
    if (m.part) return mapsAnswer(PLUGIN_NO_SUCH, *this, s);                 // one that is here goes with its map
    const auto one = std::find_if(s.mapsHere.begin(), s.mapsHere.end(), [&](const auto& map) { return !map.disk && map.region == m.region; });
    if (one == s.mapsHere.end()) return mapsAnswer(PLUGIN_NO_SUCH, *this, s);
    if (onMap(s) && one->path == s.mapPath) {
        s.store->explain(Maps::Why::Guiding, m.region);
        ++s.mapsChange, tell(*this, s);
        return mapsAnswer(PLUGIN_REFUSED, *this, s);
    }
    const bool done = s.store->remove(MapHere(*one));
    s.store->explain(done ? Maps::Why::None : Maps::Why::NotWritten, m.region);
    seeMaps(*this, s);
    return mapsAnswer(done ? PLUGIN_OK : PLUGIN_REFUSED, *this, s);
}

NavMapsAnswer NavigationPlugin::handle_call(const NavMapChoose& m, NavigationPluginState& s) {
    if (!s.store) return mapsAnswer(PLUGIN_REFUSED, *this, s);
    std::string path;
    for (const auto& map : s.mapsHere)
        if (map.region == m.region) path = map.path;                         // of a region that is on the disk too: the loaded one
    if (m.region[0] && path.empty()) return mapsAnswer(PLUGIN_NO_SUCH, *this, s);
    if (!s.store->choose(path)) return mapsAnswer(PLUGIN_REFUSED, *this, s);
    seeMaps(*this, s);
    return mapsAnswer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavKeep& m, NavigationPluginState& s) {
    const auto* to = s.preview.number ? &s.preview.to : destination(s);
    if (!to) return answer(PLUGIN_NO_SUCH, *this, s);
    if (!s.places->save(*to, m.saved)) return answer(PLUGIN_REFUSED, *this, s);  // as many as there may be
    placed(*this, s);
    return answer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavForget& m, NavigationPluginState& s) {
    if (m.history == (m.place[0] != 0)) return answer(PLUGIN_INVALID, *this, s);
    if (!(m.history ? s.places->forgetHistory() : s.places->forget(m.place))) return answer(PLUGIN_NO_SUCH, *this, s);
    m.history ? s.named->forgetLast() : s.named->forget(m.place);    // what is forgotten is forgotten to her too
    placed(*this, s);
    return answer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavReroute&, NavigationPluginState& s) {
    if (!s.guiding) return answer(PLUGIN_NO_SUCH, *this, s);
    if (!valid(s)) return answer(PLUGIN_REFUSED, *this, s);
    plan(s, system_navigation_NavPlace(s.route.to), true);
    return answer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavStop&, NavigationPluginState& s) {
    byHand(s);
    giveUp(s);
    return answer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavDrop&, NavigationPluginState& s) {
    byHand(s);
    if (s.planning && !s.again) {
        s.planning = false;
        ++s.ticket;
        if (s.planner) s.planner->forget();
    }
    if (!s.again) s.problem = system_navigation_NavProblem_NavProblem_NAV_NO_PROBLEM;
    s.preview = {};
    return answer(PLUGIN_OK, *this, s);
}

NavigationAnswer NavigationPlugin::handle_call(const NavRemote& m, NavigationPluginState& s) {
    if (m.on && (!m.lasts_ms || m.lasts_ms > 60000)) return answer(PLUGIN_INVALID, *this, s);
    s.remote = m.on;
    s.remoteUntil = Clock::now() + milliseconds(m.lasts_ms);
    return answer(PLUGIN_OK, *this, s);
}

// ---- NavigationSpeech.

NavTrip NavigationPlugin::handle_call(const NavTripNow&, NavigationPluginState& s) { return trip(s); }

NavTripAnswer NavigationPlugin::handle_call(const NavGoTo& m, NavigationPluginState& s) {
    const auto old = std::exchange(s.wish, {});
    if (old.searching && s.finder) s.finder->forget();
    if (old.planning && s.planning && !s.again) {                    // the newer word counts
        s.planning = false;
        ++s.ticket;
        if (s.planner) s.planner->forget();
    }
    const auto no = [&](NavGo is, const std::string& say) {
        wish(s, is, say);
        return tripAnswer(PLUGIN_REFUSED, *this, s);
    };
    if (noMap(s)) return no(NAV_GO_NO_WAY, NoMap);
    if (!valid(s)) return no(NAV_GO_NO_WAY, NoPosition);
    if (m.stop_on_way && s.guiding)
        return no(NAV_GO_NO_STOPS, "A stop on the way isn't possible yet. The way to " + named(s.route.to) + " goes on; it can go there instead, if that is wanted.");
    if (m.choice) {
        if (m.choice > old.choices.size()) return no(NAV_GO_NOTHING, "That choice isn't there any more. Where to?");
        s.wish.number = old.number;
        goTo(s, old.choices[m.choice - 1]);
    } else {
        const std::string called = NamedPlaces::called(m.place);
        const bool alone = !m.street[0] && !m.town[0] && !m.number[0];
        const auto* last = s.named->last(s.guiding || s.arrived ? &s.route.to : nullptr);
        if (const auto* one = alone ? s.named->find(called) : nullptr) goTo(s, Target{one->place, -1, false, one->name});
        else if (alone && called == "last" && last) goTo(s, Target{*last, -1, false, last->name});
        else if (alone && called == "last") return no(NAV_GO_NOT_SAVED, "There is no last place: it has guided nowhere yet, or that was forgotten.");
        else if (alone && (called == "home" || called == "work"))
            return no(NAV_GO_NOT_SAVED, "No place is saved as " + called + " yet. Tell me the address and I save it.");
        else {
            auto to = whither(s, m.place, m.street, m.number, m.town);
            to.near_destination = m.near == NAV_NEAR_DESTINATION;
            search(s, std::move(to), "");
        }
    }
    hurry(*this, s);
    return tripAnswer(s.wish.is == NAV_GO_STARTED || s.wish.is == NAV_GO_LOOKING ? PLUGIN_OK : PLUGIN_REFUSED, *this, s);     // a question is no deed that is done
}

NavTripAnswer NavigationPlugin::handle_call(const NavEnd&, NavigationPluginState& s) {
    const bool looking = s.wish.searching || s.wish.planning;
    const std::string to = s.guiding ? named(s.route.to) : "";
    byHand(s);
    s.wish = {};
    if (!s.guiding && !s.arrived && !looking && !s.planning && !s.resume) {
        wish(s, NAV_GO_NOTHING, "It isn't guiding anywhere.");
        return tripAnswer(PLUGIN_NO_SUCH, *this, s);
    }
    giveUp(s);
    auto done = tripAnswer(PLUGIN_OK, *this, s);
    put(done.state.say, to.empty() ? "It has stopped." : "Guidance to " + to + " has stopped.");
    return done;
}

// A town is reached at its edge, more or less; anything else when it can be seen.
constexpr double InTown = 1500, AtPlace = 300;

NavNearIs NavigationPlugin::handle_call(const NavNearAsk& m, NavigationPluginState& s) {
    NavNearIs is{};
    is.able = noMap(s) ? NAV_NO_MAP : valid(s) ? NAV_READY : NAV_NO_POSITION;
    const auto no = [&](NavGo go, const std::string& say) {
        is.reason = PLUGIN_REFUSED, is.go = go;
        put(is.say, say);
        return is;
    };
    const auto of = [&](const Target& to) {
        is.reason = PLUGIN_OK, is.go = NAV_GO_NONE;
        put(is.name, to.place.name), put(is.where, to.place.where);
        if (!valid(s)) return is;
        const double metres = length(s.at, {to.place.latitude, to.place.longitude});
        put(is.away, distance(metres));
        is.there = metres <= (to.settlement ? InTown : AtPlace);
        return is;
    };
    if (!m.street[0] && !m.town[0] && !m.number[0])
        if (const auto* one = s.named->find(NamedPlaces::called(m.place))) return of(Target{one->place, -1, false, one->name});
    if (noMap(s) || !s.seeker) return no(NAV_GO_NO_WAY, NoMap);
    const std::string words = std::string(m.place) + '\n' + m.street + '\n' + m.number + '\n' + m.town;
    const auto known = [&] { return std::find_if(s.sought.begin(), s.sought.end(), [&](const auto& k) { return k.words == words; }); };
    if (known() == s.sought.end()) {
        if (m.choice && s.seeking != words) return no(NAV_GO_NOTHING, "That choice isn't there any more. Which place?");
        if (s.seeking != words) s.seeker->ask(++s.seeks, whither(s, m.place, m.street, m.number, m.town)), s.seeking = words;
        s.seeker->await(Patience);
        auto done = s.seeker->take();
        if (!done || done->first != s.seeks) return no(NAV_GO_LOOKING, "It is still being looked for. Ask once more.");
        s.seeking.clear();
        if (s.sought.size() >= 16) s.sought.erase(s.sought.begin());
        s.sought.push_back({words, std::move(done->second)});
    }
    const Where& w = known()->is;
    if (m.choice) return m.choice <= w.found.size() ? of(w.found[m.choice - 1]) : no(NAV_GO_NOTHING, "That choice isn't there any more. Which place?");
    if (w.is == Where::Is::Clear) return of(w.found[0]);
    if (w.is == Where::Is::Nothing) return no(NAV_GO_NOTHING, "No place was said. Which one?");
    for (const auto& c : w.found) {
        if (is.choices_count == std::size(is.choices)) break;
        auto& one = is.choices[is.choices_count++];
        one.choice = is.choices_count;
        put(one.name, c.place.name), put(one.where, c.place.where);
        if (c.away >= 0) put(one.away, distance(c.away));
    }
    return no(w.is == Where::Is::NoTown || w.is == Where::Is::NotThere ? NAV_GO_NOT_FOUND : NAV_GO_WHICH, question(w));
}

// `say` has what was saved, or why nothing was.
NavTripAnswer NavigationPlugin::handle_call(const NavSave& m, NavigationPluginState& s) {
    const auto old = s.wish;
    if (old.searching || old.planning) byHand(s);
    s.wish = {};
    const std::string name = NamedPlaces::called(m.name);
    const auto no = [&](NavGo is, const std::string& say, PluginReason reason = PLUGIN_REFUSED) {
        wish(s, is, say);
        return tripAnswer(reason, *this, s);
    };
    if (name.empty() || name == "last") return no(NAV_GO_NOTHING, "Under which name shall it be saved?", PLUGIN_INVALID);
    if (m.choice) {
        if (m.choice > old.choices.size()) return no(NAV_GO_NOTHING, "That choice isn't there any more. Which place shall be saved?", PLUGIN_NO_SUCH);
        const auto& one = old.choices[m.choice - 1];
        saveAs(*this, s, name, one.place, houseNote(one, old.number));
    } else if (m.place[0] || m.street[0] || m.town[0]) {
        if (noMap(s)) return no(NAV_GO_NO_WAY, NoMap);
        search(s, whither(s, m.place, m.street, m.number, m.town), name);
        hurry(*this, s);
        if (s.wish.searching) {
            s.finder->forget();
            return no(NAV_GO_NOT_FOUND, "The search took too long, so nothing was saved. Ask once more.");
        }
    } else if (m.here) {
        if (!valid(s)) return no(NAV_GO_NO_WAY, "It isn't known where the car is right now, so this place can't be saved.");
        system_navigation_NavPlace place{};
        std::string shown = m.name;
        shown[0] = char(std::toupper(static_cast<unsigned char>(shown[0])));
        put(place.name, shown);
        place.latitude = s.at.latitude, place.longitude = s.at.longitude;
        saveAs(*this, s, name, place);
    } else if (const auto* to = destination(s)) saveAs(*this, s, name, system_navigation_NavPlace(*to));
    else return no(NAV_GO_NOTHING, "Which place shall be saved as " + name + ": where the car is now, or an address?", PLUGIN_INVALID);
    if (s.wish.is) return tripAnswer(PLUGIN_REFUSED, *this, s);      // a question, or nothing found
    auto done = tripAnswer(PLUGIN_OK, *this, s);
    put(done.state.say, s.wish.first);
    return done;
}

NavTripAnswer NavigationPlugin::handle_call(const NavUnsave& m, NavigationPluginState& s) {
    const std::string name = NamedPlaces::called(m.name);
    if (name == "last") {
        s.named->forgetLast();
        s.places->forgetHistory();
        placed(*this, s);
        return tripAnswer(PLUGIN_OK, *this, s);
    }
    const auto* one = s.named->find(name);
    if (!one) {
        wish(s, NAV_GO_NOT_SAVED, "No place is saved as " + name + ".");
        return tripAnswer(PLUGIN_NO_SUCH, *this, s);
    }
    const std::string id = one->place.id;
    s.named->drop(name);
    if (std::none_of(s.named->all().begin(), s.named->all().end(), [&](const auto& n) { return id == n.place.id; })) s.places->forget(id);
    placed(*this, s);
    return tripAnswer(PLUGIN_OK, *this, s);
}

}  // namespace system_navigation
