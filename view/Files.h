// Where the map is read from: files of this unit, and nothing over the network.
#pragma once
#include <QMapLibre/Settings>
#include <QString>

namespace navigation {

// Every address that is not a file here (file:, or a PMTiles archive that is one) is replaced by one that asks nobody.
QMapLibre::Settings settings();
// The style of a file of the maps' folder (MAPS/share/styles/NAME/style.json), as a text: its addresses begin with
// file:///MAPS/, wherever the folder lies. Empty: it cannot be read.
QString style(const QString& address);
// How many were held back since the start: a style that names the network is a fault of ours.
int held();

}  // namespace navigation
