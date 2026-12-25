// Where the ways come from. Nothing of a way or of a position is written to any log.
#pragma once

#include "system/navigation/navigation.pb.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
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
    // `heading`: where the car is driving to, degrees from north, so that the way does not begin with a turn back; -1: it stands.
    // `given_up` is asked now and then: true, and the answer is not wanted any more.
    virtual Planned plan(Point from, int heading, const system_navigation_NavPlace& to, const std::function<bool()>& given_up) = 0;
};
// Valhalla on the bundle's tiles (MAPS/valhalla/). Opens nothing before the first way.
std::unique_ptr<Router> valhallaRouter(const std::string& maps);

}  // namespace system_navigation
