#include "Router.hh"

#include <cmath>
#include <utility>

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

Planner::Planner(std::unique_ptr<Router> router, std::function<void()> ready)
    : m_router(std::move(router)), m_ready(std::move(ready)), m_thread([this] { run(); }) {}

Planner::~Planner() {
    {
        const std::lock_guard lock(m_mutex);
        m_stop = true;
        m_wanted = 0;
    }
    m_wake.notify_one();
    m_thread.join();
}

void Planner::ask(uint32_t ticket, Point from, const system_navigation_NavPlace& to) {
    {
        const std::lock_guard lock(m_mutex);
        m_asked = Asked{ticket, from, to};
        m_wanted = ticket;
        m_done.reset();
    }
    m_wake.notify_one();
}

void Planner::forget() {
    const std::lock_guard lock(m_mutex);
    m_asked.reset();
    m_done.reset();
    m_wanted = 0;
}

std::optional<std::pair<uint32_t, Planned>> Planner::take() {
    const std::lock_guard lock(m_mutex);
    return std::exchange(m_done, std::nullopt);
}

bool Planner::givenUp(uint32_t ticket) {
    const std::lock_guard lock(m_mutex);
    return m_wanted != ticket;
}

void Planner::run() {
    std::unique_lock lock(m_mutex);
    while (true) {
        m_wake.wait(lock, [this] { return m_stop || m_asked; });
        if (m_stop) return;
        const Asked asked = *std::exchange(m_asked, std::nullopt);
        lock.unlock();
        Planned planned = m_router->plan(asked.from, asked.to, [&] { return givenUp(asked.ticket); });
        lock.lock();
        if (m_wanted != asked.ticket) continue;
        m_done.emplace(asked.ticket, std::move(planned));
        lock.unlock();
        m_ready();
        lock.lock();
    }
}

}  // namespace system_navigation
