// Where the ways come from: `Router`, and `Planner`, which asks one on a thread of its own so that the node goes on
// answering. Nothing of a way or of a position is written to any log.
#pragma once

#include "system/navigation/navigation.pb.h"

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace system_navigation {

struct Point { double latitude = 0, longitude = 0; };
double length(Point a, Point b);                                     // metres, on a plane about them
std::pair<double, double> metres(Point a, Point b);                  // to the east, to the north

struct Route {
    uint32_t number = 0;
    system_navigation_NavPlace to{};
    std::vector<Point> points;
    std::vector<double> along;                                       // of each point, metres from the start
    std::vector<system_navigation_NavManoeuvre> manoeuvres;          // by their distance from the start; the last is there
    std::vector<double> at_s;                                        // of each manoeuvre, seconds from the start
    uint32_t metres = 0, seconds = 0;
    void measure();                                                  // `along`, of the points
};
struct Planned {
    system_navigation_NavProblem problem = system_navigation_NavProblem_NavProblem_NAV_NO_PROBLEM;
    Route route;
};

struct Router {
    virtual ~Router() = default;
    // `given_up` is asked now and then: true, and the answer is not wanted any more.
    virtual Planned plan(Point from, const system_navigation_NavPlace& to, const std::function<bool()>& given_up) = 0;
};
// Valhalla on the bundle's tiles (MAPS/valhalla/). Opens nothing before the first way.
std::unique_ptr<Router> valhallaRouter(const std::string& maps);

class Planner {
public:
    // `ready` is called on the planner's thread: the answer waits in take().
    Planner(std::unique_ptr<Router> router, std::function<void()> ready);
    ~Planner();
    void ask(uint32_t ticket, Point from, const system_navigation_NavPlace& to);     // what was asked before is given up
    void forget();
    std::optional<std::pair<uint32_t, Planned>> take();

private:
    struct Asked { uint32_t ticket; Point from; system_navigation_NavPlace to; };
    void run();
    bool givenUp(uint32_t ticket);
    std::unique_ptr<Router> m_router;
    std::function<void()> m_ready;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::optional<Asked> m_asked;
    std::optional<std::pair<uint32_t, Planned>> m_done;
    uint32_t m_wanted = 0;                                           // the ticket whose answer is wanted; 0: none
    bool m_stop = false;
    std::thread m_thread;
};

}  // namespace system_navigation
