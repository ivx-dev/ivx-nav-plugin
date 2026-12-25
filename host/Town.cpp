#include "Town.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>

namespace town {
namespace {
constexpr int Columns = 22, Rows = 28;
constexpr double West = 10.7180, South = 59.9030, Block = 160, M = 111320;
const double Narrow = std::cos(59.92 * M_PI / 180);

bool main(int line) { return line % 4 == 2; }
double wobble(int a, int b) { return std::sin(a * 1.7 + b * 0.6) * 16 + std::sin(a * 0.35 - b * 0.9) * 12; }
QPointF place(double column, double row) { return {West + column * Block / (M * Narrow), South + row * Block / M}; }
QPointF moved(QPointF p, double east, double north) { return {p.x() + east / (M * Narrow), p.y() + north / M}; }
QJsonArray json(QPointF p) { return {p.x(), p.y()}; }
bool park(int c, int r) { return (c >= 11 && c <= 13 && r >= 4 && r <= 7) || (c >= 3 && c <= 4 && r >= 16 && r <= 18); }
bool water(int c, int r) { return c >= 17 && r < 13 + (c - 17); }

QJsonObject feature(const char* type, const QJsonArray& coordinates, const char* kind) {
    return {{"type", "Feature"}, {"properties", QJsonObject{{"kind", kind}}},
            {"geometry", QJsonObject{{"type", type}, {"coordinates", coordinates}}}};
}
QJsonArray ring(std::initializer_list<QPointF> points) {
    QJsonArray r;
    for (auto p : points) r.append(json(p));
    r.append(json(*points.begin()));
    return {r};
}
QJsonObject layer(const char* id, const char* type, const char* kind, const QJsonObject& paint) {
    QJsonObject l{{"id", id}, {"type", type}, {"source", "town"}, {"filter", QJsonArray{"==", "kind", kind}}, {"paint", paint}};
    if (!qstrcmp(type, "line")) l["layout"] = QJsonObject{{"line-cap", "round"}, {"line-join", "round"}};
    return l;
}
QJsonObject wide(double at12, double at18) {  // pixels by the zoom
    return {{"base", 1.6}, {"stops", QJsonArray{QJsonArray{12, at12}, QJsonArray{18, at18}}}};
}
}  // namespace

QPointF at(Node n) { return moved(place(n.column, n.row), wobble(n.column, n.row), wobble(n.row, n.column)); }

QPointF metres(QPointF a, QPointF b) { return {(b.x() - a.x()) * M * Narrow, (b.y() - a.y()) * M}; }

QString street(Node from, Node to) {
    static const char* const up[] = {"Elm Street", "Tanner Lane", "Northway", "Mill Street", "Orchard Road", "Weaver Lane"};
    static const char* const across[] = {"Harbour Road", "Quay Street", "Hill Road", "Chapel Street", "Station Road", "School Lane", "Bridge Street"};
    return from.column == to.column ? up[from.column % 6] : across[from.row % 7];
}

QString style(bool night) {
    QJsonArray all;
    for (int c = 0; c + 1 < Columns; ++c)
        for (int r = 0; r + 1 < Rows; ++r) {
            const QPointF a = at({c, r}), b = at({c + 1, r}), d = at({c, r + 1}), e = at({c + 1, r + 1});
            if (water(c, r) || park(c, r)) {
                all.append(feature("Polygon", ring({a, b, e, d}), water(c, r) ? "water" : "park"));
                continue;
            }
            for (int x = 0; x < 3; ++x)
                for (int y = 0; y < 3; ++y) {
                    if (x == 1 && y == 1) continue;  // the yard
                    const auto in = [&](double u, double v) {
                        return QPointF(a.x() * (1 - u) * (1 - v) + b.x() * u * (1 - v) + d.x() * (1 - u) * v + e.x() * u * v,
                                       a.y() * (1 - u) * (1 - v) + b.y() * u * (1 - v) + d.y() * (1 - u) * v + e.y() * u * v);
                    };
                    const double u = 0.14 + x * 0.25, v = 0.14 + y * 0.25, w = 0.17 + 0.03 * ((c + x + r) % 3), h = 0.17 + 0.03 * ((r + y) % 3);
                    all.append(feature("Polygon", ring({in(u, v), in(u + w, v), in(u + w, v + h), in(u, v + h)}), "building"));
                }
        }
    const auto road = [&](Node from, Node step, int count, bool big) {
        QJsonArray line;
        const auto end = [&] {
            if (line.size() > 1) all.append(feature("LineString", line, big ? "main" : "street"));
            line = {};
        };
        for (int i = 0; i < count; ++i) {
            const Node n{from.column + i * step.column, from.row + i * step.row};
            line.append(json(at(n)));
            if (!big && (water(n.column, n.row) || park(n.column, n.row))) end();
        }
        end();
    };
    for (int c = 0; c < Columns; ++c) road({c, 0}, {0, 1}, Rows, main(c));
    for (int r = 0; r < Rows; ++r) road({0, r}, {1, 0}, Columns, main(r));

    const auto pick = [night](const char* dark, const char* light) { return QString(night ? dark : light); };
    const QJsonObject source{{"type", "geojson"}, {"data", QJsonObject{{"type", "FeatureCollection"}, {"features", all}}}};
    const QJsonArray layers{
        QJsonObject{{"id", "ground"}, {"type", "background"}, {"paint", QJsonObject{{"background-color", pick("#1b1512", "#efe6dc")}}}},
        layer("water", "fill", "water", {{"fill-color", pick("#16232b", "#b9d3dc")}}),
        layer("park", "fill", "park", {{"fill-color", pick("#1d2618", "#cfdcb8")}}),
        layer("building", "fill", "building", {{"fill-color", pick("#2a211c", "#e0d3c6")}}),
        layer("street", "line", "street", {{"line-color", pick("#4a3d35", "#ffffff")}, {"line-width", wide(1, 18)}}),
        layer("main", "line", "main", {{"line-color", pick("#6b5649", "#f6d9a8")}, {"line-width", wide(2.5, 30)}}),
    };
    return QJsonDocument(QJsonObject{{"version", 8}, {"sources", QJsonObject{{"town", source}}}, {"layers", layers}}).toJson(QJsonDocument::Compact);
}

}  // namespace town
