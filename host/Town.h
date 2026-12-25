// An invented town, where the service's stand-ins have their five places: no street of it is anyone's. For the map
// without a provider and without the network.
#pragma once
#include <QPointF>
#include <QString>
#include <vector>

namespace town {
struct Node { int column, row; };
QPointF at(Node node);                       // x longitude, y latitude
QString street(Node from, Node to);          // the name of the street between two neighbours
QString style(bool night = true);            // the whole town as a style of the map's library
QPointF metres(QPointF from, QPointF to);    // east, north
}  // namespace town
