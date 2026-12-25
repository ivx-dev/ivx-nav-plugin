// Where the map is read from: files of this unit, and nothing over the network.
#pragma once
#include <QMapLibre/Settings>
#include <QString>

namespace navigation {

// Every address that is not a file here (file:, or a PMTiles archive that is one) is replaced by one that asks nobody.
QMapLibre::Settings settings();
// How many were held back since the start: a style that names the network is a fault of ours.
int held();

}  // namespace navigation
