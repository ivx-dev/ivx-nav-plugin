// What Nina's calls become on a real bundle, through the process itself, and how long each takes: for measuring. No route or address of it is kept.
//   unshare -rn bazel-bin/tests/service/go PROCESS MAPS OWN LAT LON < CALLS     OWN: the plugin's own maps' folder; a call a line: place|street|number|town
#include "NodeRef.hh"
#include "TipcMux.hh"
#include "lib/NavigationPlugin.hh"
#include "lib/ivx_plugin_codecs.hh"

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>

namespace rt = ::theia::runtime;
using namespace system_navigation;
using Clock = std::chrono::steady_clock;

struct Navigation { static constexpr const char* kNodeName = "navigation_plugin"; };
static pid_t process = 0;
template <class Answer, class Request> static Answer ask(const Request& m) {
    rt::RemoteRef<Navigation, 0xD0495301u, 20u> navigation;
    for (int i = 0; i < 100 && !navigation.connect(100); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const auto r = rt::call<Answer>(navigation, m, 0, 3000);
    if (r.tag == rt::CallTag::Reply) return r.reply;
    std::fprintf(stderr, "no answer\n");
    kill(process, SIGKILL);
    std::_Exit(1);
}
template <size_t N> static void put(char (&to)[N], const std::string& from) { to[from.copy(to, N - 1)] = '\0'; }

int main(int argc, char** argv) {
    if (argc != 6) return std::fprintf(stderr, "go PROCESS MAPS OWN LAT LON < CALLS\n"), 2;
    rt::TipcMux mux;
    rt::set_process_mux(&mux);
    mux.start();
    char work[] = "/tmp/go.XXXXXX";
    if (!mkdtemp(work)) return 1;
    const std::string at = work;
    for (const char* f : {"/state", "/state/navigation", "/run", "/run/navigation"}) mkdir((at + f).c_str(), 0700);
    std::ofstream(at + "/navigation.json") << "{ \"package\": \"system.navigation\", \"nodes\": { \"navigation_plugin\": { \"maps\": \"" << argv[2] << "\", \"own_maps\": \"" << argv[3] << "\" } } }";
    setenv("IVX_PLUGIN_STATE", (at + "/state").c_str(), 1), setenv("IVX_PLUGIN_RUN", (at + "/run").c_str(), 1), setenv("THEIA_CONFIG", (at + "/navigation.json").c_str(), 1);
    process = fork();
    if (!process) {
        (void)!freopen((at + "/log").c_str(), "w", stdout), dup2(1, 2);
        execl(argv[1], argv[1], nullptr);
        std::_Exit(127);
    }
    NavFix here{};
    here.latitude = std::atof(argv[4]), here.longitude = std::atof(argv[5]), here.accuracy_m = 5, here.lasts_ms = 60000;
    for (std::string line; std::getline(std::cin, line);) {
        NavGoTo m{};
        std::istringstream in(line);
        std::string place, street, number, town;
        std::getline(in, place, '|'), std::getline(in, street, '|'), std::getline(in, number, '|'), std::getline(in, town, '|');
        put(m.place, place), put(m.street, street), put(m.number, number), put(m.town, town);
        if (ask<NavigationAnswer>(here).reason != system_ivx_plugin::PLUGIN_OK) return std::fprintf(stderr, "no position\n"), kill(process, SIGKILL), 1;
        const auto from = Clock::now();
        const auto ms = [&] { return int(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - from).count()); };
        auto t = ask<NavTripAnswer>(m).state;
        const int answered = ms();
        const bool looking = t.go == NAV_GO_LOOKING;
        while (t.go == NAV_GO_LOOKING && ms() < 60000) std::this_thread::sleep_for(std::chrono::milliseconds(20)), t = ask<NavTrip>(NavTripNow{});
        std::printf("%s\n    go %d, %d ms%s: %s\n", line.c_str(), int(t.go), answered, looking ? (" (looking), then " + std::to_string(ms())).c_str() : "", t.say);
        if (t.next_turn[0]) std::printf("    next: %s\n", t.next_turn);
        ask<NavTripAnswer>(NavEnd{});
    }
    kill(process, SIGKILL), waitpid(process, nullptr, 0);
    (void)!std::system(("rm -r " + at).c_str());
    std::fflush(stdout);
    std::_Exit(0);
}
