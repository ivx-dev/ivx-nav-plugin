// The presenter's state as qml/ reads it, and what a person asks for as the presenter's operations.
#include "lib/NavigationView.hh"

#include "lib/ivx_plugin_codecs.hh"

#include <cmath>

namespace system_navigation {

namespace rt = ::theia::runtime;

namespace {

QString word(NavTurn t) {  // qml/Guide.js
    switch (t) {
    case NAV_LEFT: return "left";
    case NAV_RIGHT: return "right";
    case NAV_ARRIVE: return "arrive";
    case NAV_SLIGHT_RIGHT: return "slight";
    case NAV_SLIGHT_LEFT: return "slightL";
    case NAV_SHARP_RIGHT: return "sharpR";
    case NAV_SHARP_LEFT: return "sharpL";
    case NAV_UTURN: return "uturn";
    case NAV_EXIT_RIGHT: return "exitR";
    case NAV_EXIT_LEFT: return "exitL";
    case NAV_MERGE: return "merge";
    case NAV_ROUNDABOUT: return "round";
    case NAV_FERRY: return "ferry";
    default: return "straight";
    }
}
QString word(NavPhase p) {
    switch (p) {
    case NAV_PREVIEW: return "preview";
    case NAV_GUIDING: return "guiding";
    case NAV_ARRIVED: return "arrived";
    default: return "browsing";
    }
}
QString word(NavFixState f) { return f == NAV_FIX_VALID ? "valid" : f == NAV_FIX_EXPIRED ? "expired" : "none"; }

QString word(NavMapIs is) {  // qml/Maps.qml
    switch (is) {
    case NAV_MAP_OFFERED: return "offered";
    case NAV_MAP_HERE: return "here";
    case NAV_MAP_ON_DISK: return "disk";
    case NAV_MAP_LOADING: return "loading";
    case NAV_MAP_CHECKING: return "checking";
    case NAV_MAP_STOPPED: return "stopped";
    default: return {};
    }
}
QString word(NavMapsProblem p) {
    switch (p) {
    case NAV_MAPS_NO_PROBLEM: return {};
    case NAV_MAPS_NO_FOLDER: return "no_folder";
    case NAV_MAPS_NO_SERVER: return "no_server";
    case NAV_MAPS_NOT_REACHED: return "not_reached";
    case NAV_MAPS_REFUSED: return "refused";
    case NAV_MAPS_ENDED: return "ended";
    case NAV_MAPS_NO_ROOM: return "no_room";
    case NAV_MAPS_BROKEN: return "broken";
    case NAV_MAPS_NOT_THERE: return "not_there";
    case NAV_MAPS_GUIDING: return "guiding";
    case NAV_MAPS_NO_FIT: return "no_fit";
    default: return "not_written";
    }
}
QVariantMap maps(const NavMaps& m) {
    QVariantList all;
    for (size_t i = 0; i < m.map_count; ++i) {
        const auto& one = m.map[i];
        all.append(QVariantMap{{"region", QString::fromUtf8(one.region)}, {"name", QString::fromUtf8(one.name)}, {"version", QString::fromUtf8(one.version)},
                               {"is", word(one.is)}, {"size_mb", one.size_mb}, {"percent", one.percent}, {"shown", one.shown}, {"chosen", one.chosen},
                               {"newer", QString::fromUtf8(one.newer)}, {"attribution", QString::fromUtf8(one.attribution)}, {"part", one.part}, {"search", QString::fromUtf8(one.search)}});
    }
    return {{"maps", all}, {"looking", m.looking}, {"listed", m.listed}, {"problem", word(m.problem)}, {"problem_region", QString::fromUtf8(m.problem_region)},
            {"needs_mb", m.needs_mb}, {"has_mb", m.has_mb}, {"problem_part", m.problem_part}};
}

double apart(double a, double b, double c, double d) {  // metres
    constexpr double Earth = 6371000, Rad = M_PI / 180;
    const double s = std::sin((c - a) * Rad / 2), t = std::sin((d - b) * Rad / 2);
    return 2 * Earth * std::asin(std::sqrt(s * s + std::cos(a * Rad) * std::cos(c * Rad) * t * t));
}

template <size_t N> bool put(char (&to)[N], const QVariant& from) {
    const auto text = from.toString().toUtf8();
    if (text.isEmpty() || size_t(text.size()) >= N) return false;
    std::copy(text.begin(), text.end(), to);
    return true;
}

// The line of a way, a part after the other. Without `points` when there is no such way any more.
std::optional<QVariantMap> line(NavigationInView::Ref& plugin, uint32_t number) {
    QVariantList points;
    for (uint32_t all = 1; uint32_t(points.size()) < all;) {
        NavRouteAsk m{};
        m.number = number;
        m.from = uint32_t(points.size());
        const auto r = rt::call<NavRoutePart>(plugin, m, 0, 1000);
        if (r.tag != rt::CallTag::Reply) return std::nullopt;
        if (r.reply.reason != system_ivx_plugin::PLUGIN_OK || !r.reply.count) return QVariantMap{{"done", false}};
        all = r.reply.points;
        int64_t at[2] = {0, 0};  // each part begins anew
        const char* p = r.reply.shape;
        for (uint32_t i = 0; i < r.reply.count; ++i) {
            for (auto& v : at) {
                uint64_t bits = 0;
                for (int shift = 0; *p && shift < 60; shift += 5) {
                    const int b = *p++ - 63;
                    bits |= uint64_t(b & 0x1f) << shift;
                    if (b < 0x20) break;
                }
                v += bits & 1 ? ~int64_t(bits >> 1) : int64_t(bits >> 1);
            }
            points.append(QVariant(QVariantList{double(at[0]) / 1e6, double(at[1]) / 1e6}));
        }
    }
    return QVariantMap{{"done", true}, {"points", points}};
}

template <class M> std::optional<QVariantMap> asked(NavigationInView::Ref& plugin, const M& m, const NavigationInView::Tell& tell) {
    const auto r = rt::call<NavigationAnswer>(plugin, m, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    tell(r.reply.state);
    return QVariantMap{{"done", r.reply.reason == system_ivx_plugin::PLUGIN_OK}};
}

template <class M> std::optional<QVariantMap> askedMaps(NavigationInView::Ref& plugin, const M& m) {
    const auto r = rt::call<NavMapsAnswer>(plugin, m, 0, 2000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return QVariantMap{{"done", r.reply.reason == system_ivx_plugin::PLUGIN_OK}, {"maps", maps(r.reply.maps)}};
}

}  // namespace

std::optional<NavigationState> NavigationInView::read(Ref& plugin) {
    const auto r = rt::call<NavigationState>(plugin, NavigationNow{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap NavigationInView::map(const State& s) {
    QVariantMap m{{"phase", word(s.phase)}, {"fix", word(s.fix)}, {"planning", s.planning}, {"found", s.found}, {"simulated", s.simulated},
                  {"preview", s.phase == NAV_PREVIEW ? s.preview : 0}, {"way", s.phase == NAV_BROWSING ? 0 : s.preview},
                  {"destination", QString::fromUtf8(s.destination_name)}, {"maps", s.maps[0] != 0},
                  {"places", s.places}, {"maps_change", s.maps_change}, {"kept", QString::fromUtf8(s.kept)}, {"saved", s.saved}};
    const bool somewhere = s.fix == NAV_FIX_VALID || s.fix == NAV_FIX_EXPIRED;
    if (somewhere) {
        m["latitude"] = s.latitude;
        m["longitude"] = s.longitude;
        if (s.heading >= 0) m["heading"] = s.heading;
    }
    if (s.has_offer && s.offer.number)
        m["offer"] = QVariantMap{{"number", s.offer.number}, {"destination", QString::fromUtf8(s.offer.destination_name)}, {"remaining_m", s.offer.distance_m},
                                 {"remaining_s", s.offer.duration_s}, {"kept", QString::fromUtf8(s.offer.kept)}, {"saved", s.offer.saved},
                                 {"waits", s.offer.distance_m == 0 && s.offer.duration_s == 0}};  // for the car's position
    if (s.problem == NAV_NO_ROUTE) m["problem"] = "no_route";
    if (s.problem == NAV_NO_ROUTING) m["problem"] = "no_routing";
    if (s.maps[0]) m["styles"] = "file://" + QString::fromUtf8(s.maps) + "/share/styles";  // which of them: qml/Service.qml
    if (s.phase != NAV_BROWSING) {
        const bool ahead = s.phase == NAV_PREVIEW;  // nothing of it is driven
        m["distance_m"] = s.distance_m;
        m["remaining_m"] = ahead ? s.distance_m : s.remaining_m;
        m["remaining_s"] = ahead ? s.duration_s : s.remaining_s;
    }
    const auto turn = [&](const system_navigation_NavManoeuvre& one) {
        return QVariantMap{{"turn", word(one.turn)}, {"road", QString::fromUtf8(one.road)}, {"in_m", one.at_m > s.travelled_m ? one.at_m - s.travelled_m : 0}};
    };
    if (s.has_next) m["next"] = turn(s.next);
    if (s.has_after) m["then"] = turn(s.after);
    QVariantList results;
    for (size_t i = 0; i < s.results_count; ++i) {
        const auto& p = s.results[i];
        QVariantMap one{{"id", QString::fromUtf8(p.id)}, {"name", QString::fromUtf8(p.name)}, {"where", QString::fromUtf8(p.where)}};
        if (somewhere) one["away_m"] = apart(s.latitude, s.longitude, p.latitude, p.longitude);
        results.append(one);
    }
    m["results"] = results;
    return m;
}

std::optional<QVariantMap> NavigationInView::act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell) {
    const auto number = call.arguments["number"].toUInt();
    if (call.operation == "route") return line(plugin, number);
    if (call.operation == "places") {
        const auto r = rt::call<NavPlaces>(plugin, NavPlacesAsk{}, 0, 1000);
        if (r.tag != rt::CallTag::Reply) return std::nullopt;
        QVariantList all;
        for (size_t i = 0; i < r.reply.kept_count; ++i) {
            const auto& k = r.reply.kept[i];
            all.append(QVariantMap{{"id", QString::fromUtf8(k.place.id)}, {"name", QString::fromUtf8(k.place.name)}, {"where", QString::fromUtf8(k.place.where)},
                                   {"latitude", k.place.latitude}, {"longitude", k.place.longitude}, {"saved", k.saved}});
        }
        return QVariantMap{{"done", true}, {"places", all}};
    }
    if (call.operation == "maps") {
        const auto r = rt::call<NavMaps>(plugin, NavMapsAsk{}, 0, 1000);
        if (r.tag != rt::CallTag::Reply) return std::nullopt;
        return QVariantMap{{"done", true}, {"maps", maps(r.reply)}};
    }
    if (call.operation == "maps_look") return askedMaps(plugin, NavMapsLook{});
    if (call.operation == "map_stop") return askedMaps(plugin, NavMapStop{});
    if (call.operation == "map_load") {
        NavMapLoad m{};
        m.part = call.arguments["part"].toBool();
        if (put(m.region, call.arguments["region"])) return askedMaps(plugin, m);
    }
    if (call.operation == "map_remove") {
        NavMapRemove m{};
        m.part = call.arguments["part"].toBool();
        if (put(m.region, call.arguments["region"])) return askedMaps(plugin, m);
    }
    if (call.operation == "map_choose") {
        NavMapChoose m{};
        if (put(m.region, call.arguments["region"])) return askedMaps(plugin, m);
    }
    if (call.operation == "drop") return asked(plugin, NavDrop{}, tell);
    if (call.operation == "keep") {
        NavKeep m{};
        m.saved = call.arguments["saved"].toBool();
        return asked(plugin, m, tell);
    }
    if (call.operation == "forget") {
        NavForget m{};
        m.history = call.arguments["history"].toBool();
        if (m.history || put(m.place, call.arguments["place"])) return asked(plugin, m, tell);
    }
    if (call.operation == "reroute") return asked(plugin, NavReroute{}, tell);
    if (call.operation == "stop") return asked(plugin, NavStop{}, tell);
    if (call.operation == "start") {
        NavStart m{};
        m.preview = number;
        return asked(plugin, m, tell);
    }
    if (call.operation == "search") {
        NavSearch m{};
        if (put(m.query, call.arguments["words"])) return asked(plugin, m, tell);
    }
    if (call.operation == "preview") {
        NavPreviewAsk m{};
        if (put(m.place, call.arguments["place"])) return asked(plugin, m, tell);
    }
    return QVariantMap{{"done", false}};
}

void NavigationView::init(NavigationViewState& s) { s.view.init(*this); }
void NavigationView::handle_cast(const NavigationState& m, NavigationViewState& s) { s.view.event(m); }
void NavigationView::handle_info(const char* info, NavigationViewState& s) { s.view.info(*this, info); }

}  // namespace system_navigation
