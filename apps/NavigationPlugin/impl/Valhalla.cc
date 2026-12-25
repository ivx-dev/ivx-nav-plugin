// Ways of Valhalla 3.9.3, in this process, from the bundle's tiles; the release that maps/build.sh builds them with.
#include "Router.hh"

#include <boost/property_tree/ptree.hpp>
#include <valhalla/baldr/rapidjson_utils.h>
#include <valhalla/exceptions.h>
#include <valhalla/midgard/encoded.h>
#include <valhalla/midgard/logging.h>
#include <valhalla/proto/api.pb.h>
#include <valhalla/tyr/actor.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string_view>

namespace system_navigation {
namespace {

using Type = valhalla::DirectionsLeg::Maneuver;
#define TURN(name) system_navigation_NavTurn_NavTurn_NAV_##name

// As TrailCurrent Godwit's router.cpp has them (MIT, THIRD_PARTY_LICENSES.md).
system_navigation_NavTurn turn(int type) {
    switch (type) {
        case Type::kDestination: case Type::kDestinationRight: case Type::kDestinationLeft: return TURN(ARRIVE);
        case Type::kSlightRight: case Type::kStayRight: case Type::kMergeRight: return TURN(SLIGHT_RIGHT);
        case Type::kSlightLeft: case Type::kStayLeft: case Type::kMergeLeft: return TURN(SLIGHT_LEFT);
        case Type::kRight: return TURN(RIGHT);
        case Type::kLeft: return TURN(LEFT);
        case Type::kSharpRight: return TURN(SHARP_RIGHT);
        case Type::kSharpLeft: return TURN(SHARP_LEFT);
        case Type::kUturnRight: case Type::kUturnLeft: return TURN(UTURN);
        case Type::kRampRight: case Type::kExitRight: return TURN(EXIT_RIGHT);
        case Type::kRampLeft: case Type::kExitLeft: return TURN(EXIT_LEFT);
        case Type::kMerge: return TURN(MERGE);
        case Type::kRoundaboutEnter: case Type::kRoundaboutExit: return TURN(ROUNDABOUT);
        case Type::kFerryEnter: case Type::kFerryExit: return TURN(FERRY);
        default: return TURN(STRAIGHT);
    }
}

// A name cut to its field, never through the middle of a letter.
template <size_t N> void put(char (&to)[N], std::string_view from) {
    size_t n = std::min(from.size(), N - 1);
    if (n < from.size()) while (n && (static_cast<unsigned char>(from[n]) & 0xC0) == 0x80) --n;
    to[from.copy(to, n)] = '\0';
}

struct GivenUp {};

class Valhalla : public Router {
public:
    explicit Valhalla(std::string maps) : m_maps(std::move(maps)) {}

    Planned plan(Point from, int heading, const system_navigation_NavPlace& to, const std::function<bool()>& given_up) override {
        Planned planned;
        try {
            open();
            char asked[480], driving[64] = "";
            if (heading >= 0) std::snprintf(driving, sizeof driving, R"(,"heading":%d,"heading_tolerance":60)", heading % 360);
            std::snprintf(asked, sizeof asked, R"({"locations":[{"lat":%.7f,"lon":%.7f%s},{"lat":%.7f,"lon":%.7f}],"costing":"auto","units":"kilometers",)"
                                               R"("directions_type":"maneuvers","language":"en-US"})",
                          from.latitude, from.longitude, driving, to.latitude, to.longitude);
            const std::function<void()> interrupt = [&] { if (given_up()) throw GivenUp{}; };
            valhalla::Api api;
            m_actor->route(asked, &interrupt, &api);
            planned.route = route(api.directions().routes(0).legs(0), to);
            if (planned.route.manoeuvres.empty()) planned.problem = system_navigation_NavProblem_NavProblem_NAV_NO_ROUTE;
        } catch (const GivenUp&) {
        } catch (const valhalla::valhalla_exception_t&) {  // no road near one of the two, or none between them
            planned.problem = system_navigation_NavProblem_NavProblem_NAV_NO_ROUTE;
        } catch (const std::exception&) {                  // tiles that are not there or cannot be read
            planned.problem = system_navigation_NavProblem_NavProblem_NAV_NO_ROUTING;
            m_actor.reset();
        }
        return planned;
    }

private:
    void open() {
        if (m_actor) return;
        const std::string tiles = m_maps + "/valhalla/valhalla_tiles.tar";
        if (!std::filesystem::is_regular_file(tiles)) throw std::runtime_error("no tiles");
        boost::property_tree::ptree config;
        rapidjson::read_json(m_maps + "/valhalla/valhalla.json", config);
        // Its paths are those of the machine that built it.
        auto& tree = config.get_child("mjolnir");
        for (const char* key : {"tile_dir", "traffic_extract", "admin", "landmarks", "timezone", "transit_dir", "transit_feeds_dir", "tile_url"}) tree.erase(key);
        tree.put("tile_extract", tiles);
        tree.put("max_cache_size", 128u << 20);
        config.erase("additional_data");
        config.put("thor.clear_reserved_memory", true);    // a way is asked for now and then, and the memory is others'
        m_actor = std::make_unique<valhalla::tyr::actor_t>(config, true);
    }

    static Route route(const valhalla::DirectionsLeg& leg, const system_navigation_NavPlace& to) {
        Route r;
        r.to = to;
        for (const auto& p : valhalla::midgard::decode<std::vector<valhalla::midgard::PointLL>>(leg.shape())) r.points.push_back({p.lat(), p.lng()});
        r.measure();
        double seconds = 0;
        for (int i = 0; i < leg.maneuver_size(); ++i) {
            const auto& m = leg.maneuver(i);
            if (i && m.begin_shape_index() < r.points.size()) {   // the first is the start
                system_navigation_NavManoeuvre one{};
                one.turn = turn(m.type());
                one.at_m = uint32_t(r.along[m.begin_shape_index()] + 0.5);
                std::string road = m.street_name_size() ? m.street_name(0).value() : m.begin_street_name_size() ? m.begin_street_name(0).value() : "";
                if (m.type() == Type::kRoundaboutEnter && m.roundabout_exit_count())
                    road = "Exit " + std::to_string(m.roundabout_exit_count()) + (road.empty() ? "" : " · " + road);
                put(one.road, one.turn == TURN(ARRIVE) ? to.name : road);
                r.manoeuvres.push_back(one);
                r.at_s.push_back(seconds);
            }
            seconds += m.time();
        }
        r.seconds = uint32_t(seconds + 0.5);
        return r;
    }

    const std::string m_maps;
    std::unique_ptr<valhalla::tyr::actor_t> m_actor;
};

}  // namespace

std::unique_ptr<Router> valhallaRouter(const std::string& maps) {
    // Before anything of it runs: its log would have positions.
    static const bool silent = [] { valhalla::midgard::logging::Configure({{"type", ""}}); return true; }();
    (void)silent;
    return std::make_unique<Valhalla>(maps);
}

}  // namespace system_navigation
