// Where the map comes from, and all that it may ask of the network.
#pragma once
#include <QMapLibre/Settings>
#include <QString>

namespace navigation {

struct Provider {
    QString style;  // a style's address, or the style itself as JSON
    QString token;  // a secret: it is in no message, and `quiet` takes it out of the library's own
    bool mapbox() const { return style.startsWith("mapbox://"); }
};

// The settings of a map of this provider. Only https to Mapbox's own host leaves, and only for Mapbox's style with a
// token; every other address is replaced by one that is never fetched.
QMapLibre::Settings settings(const Provider& provider);

// What the map's library was let through to ask since the start: they are counted, for they are the owner's money.
int requests();
// ... and what was held back.
int refused();

// The token from a file outside the repository; empty when there is none.
QString token(const QString& file);

// Everything that is printed from here on goes through this: a token in an address is not printed.
void quiet();
QString clean(QString message);

}  // namespace navigation
