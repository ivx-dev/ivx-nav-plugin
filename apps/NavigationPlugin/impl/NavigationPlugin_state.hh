#pragma once

#include "Attach.h"
#include "Broker.h"
#include "CarWatch.h"
#include "Kept.h"
#include "impl/Maps.hh"
#include "impl/Places.hh"
#include "impl/Router.hh"
#include "impl/Search.hh"
#include "impl/Where.hh"
#include "impl/Worker.hh"
#include "lib/navigation_codecs.hh"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace system_navigation {

using Clock = std::chrono::steady_clock;

struct Waiting {  // a prompt that waits for the focus
    system_navigation_NavPrompt prompt;
    Clock::time_point until;
};

// What a person asked Nina for last: to go somewhere, or to save a place under a name.
struct Wish {
    system_navigation_NavGo is = system_navigation_NavGo_NavGo_NAV_GO_NONE;
    std::string say;                                   // and `is` and `choices` with it, until then
    Clock::time_point until;
    std::vector<Target> choices;
    std::string number;                                // the house's that was asked for, and is wanted of a choice too
    bool searching = false, planning = false;          // LOOKING: the finder has it, or the planner
    std::string save;                                  // not to go there: the name to save it under
    std::string first;                                 // what is said before the rest once it goes there
};

struct NavigationPluginState {
    std::string start;
    uint64_t revision = 1;
    system_navigation_NavPhase phase = system_navigation_NavPhase_NavPhase_NAV_BROWSING;   // the last that was told, for the log
    // The position: the car's, or without a Databroker as its stand-in gave it.
    std::unique_ptr<ivx::vehicle::Broker> car;
    bool simulated = true;
    bool fixed = false;
    Point at;
    int heading = -1, speed = -1;                      // degrees from north, km/h; -1: not known
    Clock::time_point fixUntil;
    Clock::time_point checkAt = Clock::time_point::max();   // the next "check"
    // Search.
    uint32_t query = 0;
    std::string searched;
    bool found = false;
    std::vector<system_navigation_NavPlace> results;
    std::unique_ptr<Worker<Wanted, std::vector<system_navigation_NavPlace>>> searcher;      // none: the tests' five places
    // The kept places.
    std::unique_ptr<KeptPlaces> places;
    std::unique_ptr<NamedPlaces> named;
    uint32_t placesRevision = 1;
    // A preview, and what is guided.
    uint32_t routes = 0;
    Route preview, route;
    // The way that is being worked out, or was last and could not be. Without a planner: the tests' two straight legs.
    struct Trip { Point from; int heading; system_navigation_NavPlace to; };
    std::unique_ptr<Worker<Trip, Planned>> planner;
    std::string version, maps;                         // the bundle; its folder where a map to draw is in it
    // The maps of this car, by region (Maps.hh). None: the tests' stand-ins.
    std::unique_ptr<Maps> store;
    std::vector<MapHere> mapsHere;                     // as they were seen last
    std::string mapPath;                               // of the one that is open
    std::vector<SearchHere> searchesHere;              // beside them
    std::string searchPath;                            // where the search that is open is: in the map, or one of these
    std::string disk;
    uint32_t mapsChange = 1;
    uint32_t ticket = 0;
    bool planning = false, again = false;              // again: from here on, for what is guided
    system_navigation_NavPlace asked{};
    system_navigation_NavProblem problem = system_navigation_NavProblem_NavProblem_NAV_NO_PROBLEM;
    bool guiding = false, arrived = false;
    Point arrivedAt{};  // where the car stood when it arrived
    // Beside the way, or on it backwards: since when, and from where the last one was asked for.
    std::optional<Clock::time_point> beside;
    Point plannedFrom;
    // What goes on after a crash: the destination, and here what the process before was guiding to, until there is a fix.
    std::unique_ptr<ivx::plugin::Kept> goesOn;
    std::optional<system_navigation_NavPlace> resume;
    uint32_t routeRevision = 0, travelled = 0, furthest = 0;  // furthest: that it has been on this route
    std::vector<Waiting> prompts;
    std::set<std::pair<uint32_t, uint32_t>> prompted;  // route revision, manoeuvre
    // Whether the car is parked. With a Databroker: State Management's word, and nobody else's. Without: as the stand-in told it.
    std::shared_ptr<std::atomic<bool>> judged;         // the watch writes it, on a thread of its own
    std::unique_ptr<ivx::CarWatch> watch;
    bool parked = false;
    Clock::time_point parkedUntil;
    // A remote display.
    bool remote = false;
    Clock::time_point remoteUntil;
    std::unique_ptr<ivx::plugin::Attach> attach;
    // Nina's part.
    Wish wish;
    uint32_t wishes = 0;                               // the finder's tickets
    struct Sought { std::string words; Where is; };
    std::vector<Sought> sought;                        // what the last words that NavNearAsk had were found to mean, on this map
    std::string seeking;                               // and those that are looked for now
    uint32_t seeks = 0;
    std::unique_ptr<Worker<Whither, Where>> seeker;    // a finder of its own: a watched place takes no wish's turn
    std::unique_ptr<Worker<Whither, Where>> finder;    // with a connection of its own; none: the tests' stand-ins, which have no map
    std::unique_ptr<ivx::plugin::Attach> nina;
    std::string ninaKnows;                             // of the trip, as she was told last that it changed
};

}  // namespace system_navigation
