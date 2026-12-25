#include "Items.h"

#include "Icon.h"
#include "MapCanvas.h"

#include <qqml.h>

void navigation_items() {
    static const int once = qmlRegisterType<navigation::MapCanvas>("Navigation.Items", 1, 0, "MapCanvas") +
                            qmlRegisterType<navigation::Icon>("Navigation.Items", 1, 0, "Icon");
    (void)once;
}
