#include "Drive.h"

#include "Town.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr double Corner = 14;     // metres before and after a turn that are driven as a curve
constexpr double InTheTurn = 5;   // metres a second
constexpr double Slowing = 45;    // metres before a turn
constexpr double Near = 5;        // of the end: there
double apart(QPointF a, QPointF b) { const auto d = town::metres(a, b); return std::hypot(d.x(), d.y()); }
}  // namespace

Drive::Drive(QObject* parent) : QObject(parent) {
    // From corner to corner; between two of them the street is followed node by node.
    const std::vector<town::Node> corners{{2, 2}, {2, 8}, {9, 8}, {9, 14}, {5, 14}, {5, 22}};
    std::vector<town::Node> nodes{corners.front()};
    for (size_t i = 1; i < corners.size(); ++i)
        while (nodes.back().column != corners[i].column || nodes.back().row != corners[i].row) {
            auto n = nodes.back();
            n.column += (corners[i].column > n.column) - (corners[i].column < n.column);
            n.row += (corners[i].row > n.row) - (corners[i].row < n.row);
            nodes.push_back(n);
        }
    const auto add = [&](QPointF p) { m_way.push_back({p, m_way.empty() ? 0 : m_way.back().along + apart(m_way.back().at, p)}); };
    add(town::at(nodes.front()));
    for (size_t i = 1; i + 1 < nodes.size(); ++i) {
        const QPointF before = town::at(nodes[i - 1]), here = town::at(nodes[i]), after = town::at(nodes[i + 1]);
        const QPointF in = here + (before - here) * (Corner / apart(before, here)), out = here + (after - here) * (Corner / apart(after, here));
        for (int k = 0; k <= 6; ++k) {
            const double t = k / 6.0;
            add(in * (1 - t) * (1 - t) + here * 2 * t * (1 - t) + out * t * t);
        }
        if ((nodes[i - 1].column == nodes[i].column) == (nodes[i].column == nodes[i + 1].column)) continue;
        const QPointF a = town::metres(before, here), b = town::metres(here, after);
        m_turns.push_back({a.x() * b.y() - a.y() * b.x() > 0 ? "left" : "right", town::street(nodes[i], nodes[i + 1]), m_way[m_way.size() - 4].along});
    }
    add(town::at(nodes.back()));
    m_turns.push_back({"arrive", "Old Library", length()});
    m_last = m_way.front().at;
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &Drive::tick);
}

size_t Drive::leg() const {
    size_t i = 1;
    while (i + 1 < m_way.size() && m_way[i].along <= m_at) ++i;
    return i;
}

double Drive::heading() const {
    const size_t i = leg();
    const auto d = town::metres(m_way[i - 1].at, m_way[i].at);
    return std::fmod(std::atan2(d.x(), d.y()) * 180 / M_PI + 360, 360);
}

void Drive::setMetres(double at) {
    m_at = std::clamp(at, 0.0, length());
    if (!m_lost) {
        const size_t i = leg();
        const double part = m_way[i].along - m_way[i - 1].along;
        m_last = m_way[i - 1].at + (m_way[i].at - m_way[i - 1].at) * (part > 0 ? (m_at - m_way[i - 1].along) / part : 0);
    }
    emit changed();
}

void Drive::setLost(bool lost) {
    m_lost = lost;
    setMetres(m_at);
}

void Drive::setRunning(bool on) {
    if (on == running()) return;
    if (on) m_since.start(), m_timer.start(1000 / std::max(1, m_rate));
    else m_timer.stop();
    emit runningChanged();
}

void Drive::tick() {
    const double seconds = m_since.restart() / 1000.0;
    if (m_lost) return;  // guidance does not go on without a position
    double v = m_speed;
    for (const auto& t : m_turns) {
        const double left = std::abs(t.along - m_at);
        if (t.turn != "arrive" && left < Slowing) v = std::min(v, InTheTurn + (m_speed - InTheTurn) * std::max(0.0, left - Corner) / (Slowing - Corner));
    }
    setMetres(m_at + v * seconds);
    if (m_at >= length()) setRunning(false);
}

QVariantList Drive::route() const {
    QVariantList all;
    for (const auto& p : m_way) all.append(QVariant(QVariantList{p.at.y(), p.at.x()}));
    return all;
}

QVariantMap Drive::state() const {
    const double left = length() - m_at;
    const bool there = left <= Near;
    QVariantMap s{{"phase", there ? "arrived" : "guiding"}, {"fix", m_lost ? "expired" : "valid"},
                  {"latitude", m_last.y()}, {"longitude", m_last.x()}, {"heading", heading()}, {"destination", "Old Library"},
                  {"distance_m", length()}, {"travelled_m", m_at}, {"remaining_m", left}, {"remaining_s", left / m_speed}};
    for (size_t i = 0; i < m_turns.size() && !there; ++i) {
        const auto& t = m_turns[i];
        if (t.along <= m_at) continue;
        s["next"] = QVariantMap{{"turn", t.turn}, {"road", t.road}, {"in_m", t.along - m_at}};
        if (i + 1 < m_turns.size()) s["then"] = QVariantMap{{"turn", m_turns[i + 1].turn}, {"road", m_turns[i + 1].road}, {"in_m", m_turns[i + 1].along - m_at}};
        break;
    }
    return s;
}
