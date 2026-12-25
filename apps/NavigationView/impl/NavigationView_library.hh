// What happens when IVI Core loads the navigation's view and when it unloads it.
#pragma once

#include "Items.h"
#include "ViewLink.h"

#define THEIA_CONSUMER_ID IVX_VIEW_NODE("navigation")

namespace system_navigation {

// `host` is Core's ViewLink. The node has its address and has not started.
inline void* node_loaded(NavigationView& node, void* host) {
    navigation_items();  // before the QML that imports them
    return node.state().view.loaded(node, host);
}

// The node has stopped: no handler runs any more.
inline void node_unloading(NavigationView& node, void* /*user*/) { node.state().view.unloading(); }

}  // namespace system_navigation
