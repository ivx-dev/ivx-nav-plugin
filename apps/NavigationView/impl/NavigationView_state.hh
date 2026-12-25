#pragma once
#include "lib/NavigationView_netgraph.hh"
#include "system/navigation/navigation.pb.h"

#include "View.h"

namespace system_navigation {

struct NavigationInView {
    using Ref = netgraph::NavigationPluginRef;
    using State = system_navigation_NavigationState;
    using Tell = std::function<void(const State&)>;

    static std::optional<State> read(Ref& plugin);
    static QVariantMap map(const State& s);
    static std::optional<QVariantMap> act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell);
};

struct NavigationViewState {
    ivx::View<NavigationInView> view;
};

}  // namespace system_navigation
