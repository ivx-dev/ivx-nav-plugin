#include "Router.hh"

#include <cmath>

namespace system_navigation {

std::pair<double, double> metres(Point a, Point b) {
    constexpr double M = 111320;
    return {(b.longitude - a.longitude) * M * std::cos((a.latitude + b.latitude) * M_PI / 360), (b.latitude - a.latitude) * M};
}
double length(Point a, Point b) { const auto [x, y] = metres(a, b); return std::hypot(x, y); }

void Route::measure() {
    along.assign(points.size(), 0);
    for (size_t i = 1; i < points.size(); ++i) along[i] = along[i - 1] + length(points[i - 1], points[i]);
    metres = points.empty() ? 0 : uint32_t(std::lround(along.back()));
}

}  // namespace system_navigation
