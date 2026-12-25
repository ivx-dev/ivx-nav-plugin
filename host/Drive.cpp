#include "Drive.h"

#include "Town.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>

namespace {
constexpr double Corner = 14;     // metres before and after a turn that are driven as a curve
constexpr double InTheTurn = 5;   // metres a second
constexpr double Slowing = 45;    // metres before a turn
constexpr double Near = 5;        // of the end: there
// East and north, in metres.
QPointF eastNorth(QPointF a, QPointF b) { return {(b.x() - a.x()) * 111320 * std::cos(a.y() * M_PI / 180), (b.y() - a.y()) * 111320}; }
double apart(QPointF a, QPointF b) { const auto d = eastNorth(a, b); return std::hypot(d.x(), d.y()); }
// Godwit's router.cpp: Valhalla's kind of manoeuvre, and its line (Google's encoding at 6 digits).
QString kind(int type) {
    switch (type) {
        case 1: case 2: case 3: return "depart";
        case 4: case 5: case 6: return "arrive";
        case 9: case 23: case 37: return "slight";
        case 16: case 24: case 38: return "slightL";
        case 10: return "right";
        case 15: return "left";
        case 11: return "sharpR";
        case 14: return "sharpL";
        case 12: case 13: return "uturn";
        case 18: case 20: return "exitR";
        case 19: case 21: return "exitL";
        case 25: return "merge";
        case 26: case 27: return "round";
        case 28: case 29: return "ferry";
        default: return "straight";
    }
}
std::vector<QPointF> line(const QByteArray& s) {
    std::vector<QPointF> out;
    int at[2] = {0, 0};
    for (qsizetype i = 0; i < s.size();) {
        for (int& v : at) {
            int shift = 0, result = 0, b = 0x20;
            while (b >= 0x20 && i < s.size()) {
                b = s.at(i++) - 63;
                result |= (b & 0x1f) << shift;
                shift += 5;
            }
            v += (result & 1) ? ~(result >> 1) : (result >> 1);
        }
        out.push_back({at[1] / 1e6, at[0] / 1e6});
    }
    return out;
}
}  // namespace

bool Drive::load(const QString& folder) {
    m_ways.clear();
    for (const auto& name : QDir(folder).entryList({"*.json"}, QDir::Files, QDir::Name | QDir::Reversed)) {
        QFile file(folder + "/" + name);
        if (!file.open(QIODevice::ReadOnly)) continue;
        const auto all = QJsonDocument::fromJson(file.readAll()).object();
        const auto leg = all["trip"].toObject()["legs"].toArray().first().toObject();
        Way way{all["id"].toString(), all["name"].toString(), all["where"].toString(), all["trip"].toObject()["summary"].toObject()["time"].toDouble(), {}, {}};
        for (const auto& p : line(leg["shape"].toString().toLatin1()))
            way.way.push_back({p, way.way.empty() ? 0 : way.way.back().along + apart(way.way.back().at, p)});
        const auto manoeuvres = leg["maneuvers"].toArray();
        for (qsizetype k = 1; k < manoeuvres.size(); ++k) {
            const auto m = manoeuvres[k].toObject();
            const int type = m["type"].toInt();
            auto names = m["street_names"].toArray();
            if (names.isEmpty()) names = m["begin_street_names"].toArray();
            QString road = names.isEmpty() ? QString() : names[0].toString();
            if (type == 26 && m.contains("roundabout_exit_count")) road = QString("Exit %1").arg(m["roundabout_exit_count"].toInt()) + (road.isEmpty() ? "" : " · " + road);
            way.turns.push_back({kind(type), type >= 4 && type <= 6 ? way.name : road, way.way.at(size_t(m["begin_shape_index"].toInt())).along});
        }
        if (way.way.size() > 1 && !way.turns.empty()) m_ways.push_back(way);
    }
    if (m_ways.empty()) return false;
    m_phase = "browsing";
    take(m_ways.front());
    m_phase = "guiding";
    take(m_ways.front());
    return true;
}

void Drive::take(const Way& way) {
    m_way = way.way, m_turns = way.turns, m_destination = way.name, m_seconds = way.seconds;
    m_at = 0;
    m_last = m_way.front().at;
    emit routeChanged();
    emit changed();
}

void Drive::ask(const QString& what, const QVariant& value) {
    if (what == "search") m_query = value.toString().trimmed();
    else if (what == "preview") {
        for (const auto& way : m_ways) if (way.id == value.toString()) { setRunning(false); m_phase = "preview"; take(way); }
    } else if (what == "start" && m_phase == "preview") { m_phase = "guiding"; setRunning(true); }
    else if (what == "stop" || (what == "drop" && m_phase == "preview")) { m_phase = "browsing"; setRunning(false); }
    emit routeChanged();
    emit changed();
}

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
        const QPointF a = eastNorth(before, here), b = eastNorth(here, after);
        m_turns.push_back({a.x() * b.y() - a.y() * b.x() > 0 ? "left" : "right", town::street(nodes[i], nodes[i + 1]), m_way[m_way.size() - 4].along});
    }
    add(town::at(nodes.back()));
    m_turns.push_back({"arrive", "Old Library", length()});
    m_ways.push_back({"library", "Old Library", "The invented town", 0, m_way, m_turns});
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
    const auto d = eastNorth(m_way[i - 1].at, m_way[i].at);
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
        if (t.turn != "arrive" && t.turn != "straight" && left < Slowing) v = std::min(v, InTheTurn + (m_speed - InTheTurn) * std::max(0.0, left - Corner) / (Slowing - Corner));
    }
    setMetres(m_at + v * seconds);
    if (m_at >= length()) setRunning(false);
}

QVariantList Drive::route() const {
    QVariantList all;
    if (m_phase == "browsing") return all;
    for (const auto& p : m_way) all.append(QVariant(QVariantList{p.at.y(), p.at.x()}));
    return all;
}

QVariantMap Drive::state() const {
    const double left = length() - m_at;
    const bool there = left <= Near;
    QVariantMap s{{"phase", there && m_phase == "guiding" ? "arrived" : m_phase}, {"parked", !running()}, {"fix", m_lost ? "expired" : "valid"},
                  {"latitude", m_last.y()}, {"longitude", m_last.x()}, {"heading", heading()}, {"destination", m_phase == "browsing" ? "" : m_destination},
                  {"distance_m", length()}, {"travelled_m", m_at}, {"remaining_m", left}, {"remaining_s", m_seconds > 0 ? m_seconds * left / length() : left / m_speed}};
    if (!m_query.isEmpty()) {
        QVariantList found;
        for (const auto& way : m_ways)
            if (way.name.startsWith(m_query, Qt::CaseInsensitive))
                found.append(QVariantMap{{"id", way.id}, {"name", way.name}, {"where", way.where}, {"away_m", apart(m_last, way.way.back().at)}});
        s["found"] = true;
        s["results"] = found;
    }
    if (m_phase == "preview") s["offer"] = QVariantMap{{"number", 1}, {"destination", m_destination}, {"remaining_m", left}, {"remaining_s", s["remaining_s"]}};
    for (size_t i = 0; i < m_turns.size() && !there && m_phase == "guiding"; ++i) {
        const auto& t = m_turns[i];
        if (t.along <= m_at) continue;
        s["next"] = QVariantMap{{"turn", t.turn}, {"road", t.road}, {"in_m", t.along - m_at}};
        if (i + 1 < m_turns.size()) s["then"] = QVariantMap{{"turn", m_turns[i + 1].turn}, {"road", m_turns[i + 1].road}, {"in_m", m_turns[i + 1].along - m_at}};
        break;
    }
    return s;
}
