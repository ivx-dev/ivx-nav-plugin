// The navigation process with Valhalla on the tiles of an invented town (town.py): routing_test PROCESS TOWN
#include "NodeRef.hh"
#include "TipcMux.hh"
#include "lib/NavigationPlugin.hh"
#include "lib/ivx_plugin_codecs.hh"

#include <dirent.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <csignal>
#include <ctime>
#include <fcntl.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <fstream>
#include <iterator>
#include <thread>

namespace rt = ::theia::runtime;
using namespace system_navigation;
using namespace system_ivx_plugin;

static int process = 0;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); if (process > 0) kill(process, SIGKILL); std::_Exit(1); } } while (false)

struct Navigation { static constexpr const char* kNodeName = "navigation_plugin"; };
template <class Answer, class Request> static Answer ask(const Request& m) {
    rt::RemoteRef<Navigation, 0xD0495301u, 20u> navigation;
    for (int i = 0; i < 50 && !navigation.connect(100); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const auto r = rt::call<Answer>(navigation, m, 0, 1000);
    CHECK(r.tag == rt::CallTag::Reply);
    return r.reply;
}
template <size_t N> static void put(char (&to)[N], const std::string& from) { to[from.copy(to, N - 1)] = '\0'; }

static NavigationState now() { return ask<NavigationState>(NavigationNow{}); }
static PluginReason fix(double latitude, double longitude, uint32_t ms) {
    NavFix m{};
    m.latitude = latitude, m.longitude = longitude, m.accuracy_m = 5, m.lasts_ms = ms;
    return ask<NavigationAnswer>(m).reason;
}
static uint32_t search(const char* query) {
    NavSearch m{};
    put(m.query, query);
    CHECK(ask<NavigationAnswer>(m).reason == PLUGIN_OK);
    return now().query;
}
static PluginReason done(uint32_t query) { NavSearchDone m{}; m.query = query; return ask<NavigationAnswer>(m).reason; }
static PluginReason preview(const char* place) { NavPreviewAsk m{}; put(m.place, place); return ask<NavigationAnswer>(m).reason; }
static PluginReason start(uint32_t number) { NavStart m{}; m.preview = number; return ask<NavigationAnswer>(m).reason; }

// Its sockets of the internet's families, bound or not, used or not: a call to anything outside would need one. Each of
// its sockets is taken over (pidfd_getfd: it is our child) and asked its family.
static int networked(int pid) {
    const int self = int(syscall(SYS_pidfd_open, pid, 0));
    CHECK(self >= 0);
    int n = 0, asked = 0;
    const std::string fds = "/proc/" + std::to_string(pid) + "/fd";
    DIR* d = opendir(fds.c_str());
    CHECK(d);
    while (const dirent* e = readdir(d)) {
        char to[64] = {};
        if (readlink((fds + "/" + e->d_name).c_str(), to, sizeof to - 1) <= 0 || std::strncmp(to, "socket:[", 8)) continue;
        const int fd = int(syscall(SYS_pidfd_getfd, self, std::atoi(e->d_name), 0));
        CHECK(fd >= 0);
        int family = 0;
        socklen_t size = sizeof family;
        CHECK(getsockopt(fd, SOL_SOCKET, SO_DOMAIN, &family, &size) == 0);
        n += family == AF_INET || family == AF_INET6 || family == AF_PACKET;
        ++asked;
        close(fd);
    }
    closedir(d);
    close(self);
    CHECK(asked > 0);  // it has its TIPC sockets: so they were seen
    return n;
}

// What the process does next, once no way is being worked out.
static NavigationState settled() {
    for (int i = 0; i < 500; ++i) {
        const auto s = now();
        if (!s.planning) return s;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(!"a way is worked out in 5 s");
    return {};
}
static NavigationState found(const char* query) {
    const uint32_t number = search(query);
    for (int i = 0; i < 500; ++i) {
        const auto s = now();
        CHECK(s.query == number);
        if (s.found) return s;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(!"a search is answered in 5 s");
    return {};
}
static std::string names(const char* query) {
    const auto s = found(query);
    std::string out;
    for (size_t i = 0; i < s.results_count; ++i) out += (i ? "; " : "") + std::string(s.results[i].name) + ", " + s.results[i].where;
    return out;
}
static NavigationState to(const char* query) {  // the first that is found
    const auto s = found(query);
    CHECK(s.results_count && preview(s.results[0].id) == PLUGIN_OK);
    return settled();
}
static void run(const char* program, const std::string& maps, const std::string& log) {
    const std::string config = std::string(getenv("TEST_TMPDIR")) + "/navigation.json";
    std::ofstream(config) << "{ \"package\": \"system.navigation\", \"nodes\": { \"navigation_plugin\": { \"maps\": \"" << maps << "\" } } }";
    setenv("THEIA_CONFIG", config.c_str(), 1);
    process = fork();
    if (!process) {
        const int out = open(log.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0600);
        dup2(out, 1), dup2(out, 2);
        execl(program, program, nullptr);
        std::_Exit(127);
    }
}
static void end(int how = SIGKILL) { kill(process, how); waitpid(process, nullptr, 0); process = 0; }
static NavPromptAnswer prompt() { return ask<NavPromptAnswer>(NavPromptNext{}); }
static std::string road(const system_navigation_NavManoeuvre& m) { return m.road; }

int main(int, char** argv) {
    rt::TipcMux mux;
    rt::set_process_mux(&mux);
    mux.start();
    const std::string log = std::string(getenv("TEST_TMPDIR")) + "/log";

    const std::string state = std::string(getenv("TEST_TMPDIR")) + "/state";
    CHECK(mkdir(state.c_str(), 0700) == 0 && mkdir((state + "/navigation").c_str(), 0700) == 0);
    setenv("IVX_PLUGIN_STATE", state.c_str(), 1);
    const std::string going = std::string(getenv("TEST_TMPDIR")) + "/run";
    CHECK(mkdir(going.c_str(), 0700) == 0 && mkdir((going + "/navigation").c_str(), 0700) == 0);
    setenv("IVX_PLUGIN_RUN", going.c_str(), 1);

    // ---- With no maps on the unit it says so, and invents no way.
    run(argv[1], "/nowhere", log);
    CHECK(fix(59.9110, 10.7300, 30000) == PLUGIN_OK);
    CHECK(names("bakery") == "" && preview("p1") == PLUGIN_NO_SUCH);
    end();
    std::puts("PASS RT-01 no maps: nothing is found, and no place is invented");

    // ---- The names there are, and no routing: it says so.
    const std::string town = std::string(get_current_dir_name()) + "/" + argv[2], half = std::string(getenv("TEST_TMPDIR")) + "/half";
    CHECK(mkdir(half.c_str(), 0700) == 0);
    std::ofstream(half + "/search.sqlite", std::ios::binary) << std::ifstream(town + "/search.sqlite", std::ios::binary).rdbuf();
    run(argv[1], half, log);
    CHECK(fix(59.9110, 10.7300, 30000) == PLUGIN_OK);
    auto s = to("bakery");
    CHECK(s.problem == NAV_NO_ROUTING && s.phase == NAV_BROWSING && s.preview == 0 && std::string(s.destination_name) == "Hill Bakery");
    CHECK(ask<NavigationAnswer>(NavStop{}).reason == PLUGIN_OK && now().problem == NAV_NO_PROBLEM);
    end();
    std::puts("PASS RT-02 names and no routing: 'no routing', and no way is invented");

    // ---- What is looked for.
    run(argv[1], town, log);
    CHECK(names("old lib") == "Old Library, Probstadt");                     // no position yet
    CHECK(fix(59.9110, 10.7300, 30000) == PLUGIN_OK);
    CHECK(names("Probstadt").rfind("Probstadt, ", 0) == 0 && names("probesti").rfind("Probstadt, ", 0) == 0);   // before what is in it; its other name
    CHECK(names("GROSSTES SCHLOSS") == "Größtes Schloß, Museum · Probstadt" && names("groesstes") == names("Größtes") && names("Größtes") == names("grosstes"));
    CHECK(names("teatrul stiintei") == "Teatrul Științei, Probstadt" && names("Teatrul \u015etiin\u0163ei") == names("teatrul stiintei"));  // the letters of old keyboards
    CHECK(names("lirbary").rfind("Old Library", 0) == 0 && names("norhtway").rfind("Northway", 0) == 0 && names("bakrey") == names("bakery"));
    CHECK(names("Tankstelle") == "Nearfuel, Fuel station · Probstadt; Fuel station, Probstadt" && names("benzinera") == names("Tankstelle") && names("tankst") == names("Tankstelle"));
    CHECK(names("tankstelle probstadt").rfind("Fuel station, Probstadt; ", 0) == 0 || names("tankstelle probstadt").rfind("Nearfuel", 0) == 0);
    CHECK(names("train station").rfind("Central Station, Railway station", 0) == 0 && names("train station").find("Underground") == std::string::npos);
    CHECK(names("9 lane probstadt") == "9 Lane, Probstadt" && names("xqzw") == "" && names("\" * ' ( OR") == "" && names("-") == "");
    for (int i = 0; i < 20; ++i) search("station");
    CHECK(names("harbour") == "The Harbour, Probstadt" && done(now().query) == PLUGIN_REFUSED);
    std::puts("PASS RT-03 names: begun, without accents, in another language, with slips, by their kind; of many asked the last alone");

    // ---- A way along the town's roads.
    s = to("bakery");
    CHECK(s.phase == NAV_PREVIEW && s.problem == NAV_NO_PROBLEM && s.route_revision == 0 && !s.has_next);
    CHECK(std::string(s.data_version) == "town 1" && std::string(s.destination_name) == "Hill Bakery");
    // Straight along the two it would be 3.8 km; Northway is closed on the way, so round by two lanes.
    CHECK(s.distance_m > 4400 && s.distance_m < 4520 && s.duration_s > 280 && s.duration_s < 310);
    CHECK(start(s.preview) == PLUGIN_OK);
    s = now();
    CHECK(s.phase == NAV_GUIDING && s.route_revision == 1 && s.next.turn == NAV_LEFT && road(s.next) == "Northway" && s.next.at_m > 1650 && s.next.at_m < 1700);
    CHECK(s.has_after && s.after.turn == NAV_LEFT && road(s.after) == "9 Lane" && s.remaining_s == s.duration_s);
    std::puts("PASS RT-04 a way along the roads there are, round the closed one; the manoeuvre next and the one after");

    // ---- Its line, in parts.
    std::vector<std::pair<double, double>> line;
    for (uint32_t from = 0, points = 1; from < points;) {
        NavRouteAsk m{};
        m.number = s.preview, m.from = from;
        const auto part = ask<NavRoutePart>(m);
        CHECK(part.reason == PLUGIN_OK && part.count > 0);
        points = part.points, from += part.count;
        double at[2] = {0, 0};
        for (const char* c = part.shape; *c;)
            for (int k = 0; k < 2; ++k) {
                int64_t v = 0;
                int shift = 0, b;
                do b = *c++ - 63, v |= int64_t(b & 0x1f) << shift, shift += 5; while (b >= 0x20);
                at[k] += double(v & 1 ? ~(v >> 1) : v >> 1) / 1e6;
                if (k) line.push_back({at[0], at[1]});
            }
        CHECK(line.size() == from);
    }
    const auto close = [](std::pair<double, double> a, double latitude, double longitude) { return std::abs(a.first - latitude) < 2e-5 && std::abs(a.second - longitude) < 2e-5; };
    CHECK(close(line.front(), 59.9110, 10.7300) && close(line.back(), 59.9300, 10.7600));
    bool corner = false;
    for (const auto& p : line) corner |= close(p, 59.9110, 10.7600);
    CHECK(corner);
    NavRouteAsk no{};
    no.number = s.preview + 1;
    CHECK(ask<NavRoutePart>(no).reason == PLUGIN_NO_SUCH);
    no.number = s.preview, no.from = uint32_t(line.size());
    CHECK(ask<NavRoutePart>(no).reason == PLUGIN_INVALID);
    std::puts("PASS RT-05 its line for the map, from here to there by the corner; of another number: no");

    // ---- Driven: the turn's prompt, and past it the next one.
    CHECK(fix(59.9110, 10.7575, 30000) == PLUGIN_OK);
    const auto said = prompt();
    CHECK(said.reason == PLUGIN_OK && std::string(said.prompt.words) == "Turn left in 140 metres, onto Northway");
    CHECK(fix(59.9150, 10.7600, 30000) == PLUGIN_OK);
    s = now();
    CHECK(road(s.next) == "9 Lane" && s.travelled_m > 2080 && s.travelled_m < 2160 && s.remaining_s < s.duration_s - 80 && s.remaining_s > 150);

    // ---- Off it, and a new way from there: what is guided stays until it is there. West Road is one way, to the south.
    CHECK(fix(59.9140, 10.7360, 30000) == PLUGIN_OK && ask<NavigationAnswer>(NavReroute{}).reason == PLUGIN_OK);
    CHECK(now().phase == NAV_GUIDING);
    s = settled();
    CHECK(s.phase == NAV_GUIDING && s.route_revision == 2 && s.travelled_m < 20 && s.problem == NAV_NO_PROBLEM);
    CHECK(ask<NavigationAnswer>(NavStop{}).reason == PLUGIN_OK && fix(59.9110, 10.7300, 30000) == PLUGIN_OK);
    s = to("library");
    CHECK(s.phase == NAV_PREVIEW && s.distance_m > 1600);     // 1 km against the one way
    std::puts("PASS RT-06 driven, and a new way from beside it; never against a one-way road");

    // ---- No way there; and one asked for while another is worked out: the later one alone.
    s = to("harbour");
    CHECK(s.problem == NAV_NO_ROUTE && s.phase == NAV_BROWSING && std::string(s.destination_name) == "The Harbour");
    s = found("probstadt");
    CHECK(s.results_count > 2);
    const std::string one = s.results[2].id, other = s.results[1].id, last = s.results[0].id;
    for (int i = 0; i < 20; ++i) CHECK(preview(one.c_str()) == PLUGIN_OK && preview(other.c_str()) == PLUGIN_OK && preview(last.c_str()) == PLUGIN_OK);
    s = settled();
    CHECK(s.phase == NAV_PREVIEW && s.problem == NAV_NO_PROBLEM && std::string(s.destination) == last);
    CHECK(preview(other.c_str()) == PLUGIN_OK && ask<NavigationAnswer>(NavStop{}).reason == PLUGIN_OK);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    s = now();
    CHECK(s.phase == NAV_BROWSING && !s.planning && s.preview == 0);
    std::puts("PASS RT-07 no road there: 'no route'; of many asked for the last alone; stopped, none comes after");

    // ---- The car's state, known for as long as it was told.
    NavCar car{};
    car.parked = true, car.lasts_ms = 200;
    CHECK(!now().parked && ask<NavigationAnswer>(car).reason == PLUGIN_OK && now().parked);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    CHECK(!now().parked);
    std::puts("PASS RT-08 parked while it is known, and not when it is not known any more");

    // ---- What is kept: where somebody was guided to, not what was only looked at; over a crash too.
    const auto kept = [] {
        const auto p = ask<NavPlaces>(NavPlacesAsk{});
        std::string out;
        for (size_t i = 0; i < p.kept_count; ++i) out += std::string(p.kept[i].saved ? "*" : "") + p.kept[i].place.name + "; ";
        return out;
    };
    const auto keep = [](bool saved) { NavKeep m{}; m.saved = saved; return ask<NavigationAnswer>(m).reason; };
    const auto forget = [](const std::string& id, bool history) { NavForget m{}; put(m.place, id); m.history = history; return ask<NavigationAnswer>(m).reason; };
    CHECK(kept() == "Hill Bakery; " && keep(true) == PLUGIN_NO_SUCH);        // guided to in RT-04; the library was a preview
    s = to("library");
    CHECK(!s.kept[0] && !s.saved && start(s.preview) == PLUGIN_OK && kept() == "Old Library; Hill Bakery; ");
    // While guided to the library, the bakery to look at: an offer, with a star of its own.
    s = to("bakery");
    CHECK(s.phase == NAV_GUIDING && std::string(s.destination_name) == "Old Library" && s.has_offer && std::string(s.offer.destination_name) == "Hill Bakery" && s.offer.distance_m > 4400);
    CHECK(ask<NavigationAnswer>(NavDrop{}).reason == PLUGIN_OK && !now().has_offer && now().phase == NAV_GUIDING);
    s = to("bakery");
    const uint32_t before = s.places;
    CHECK(s.offer.kept[0] && !s.offer.saved && keep(true) == PLUGIN_OK && now().offer.saved && !now().saved && now().places == before + 1);
    CHECK(kept() == "*Hill Bakery; Old Library; ");
    const std::string places = std::string(getenv("TEST_TMPDIR")) + "/state/navigation/places";
    struct stat of{};
    CHECK(stat(places.c_str(), &of) == 0 && (of.st_mode & 0777) == 0600);
    CHECK(networked(process) == 0);
    end();
    const auto noted = [&] {
        std::ifstream in(log);
        const std::string text{std::istreambuf_iterator<char>(in), {}};
        for (const char* secret : {"59.9", "10.7", "Northway", "Bakery", "bakery", "Library", "Harbour", "stelle", "Probstadt"}) CHECK(text.find(secret) == std::string::npos);
        return text.size();
    };
    size_t logged = noted();
    run(argv[1], town, log);
    CHECK(kept() == "*Hill Bakery; Old Library; ");
    // Killed while it guided to the library: with a fix it goes on, and once stopped it does not.
    CHECK(now().phase == NAV_BROWSING && fix(59.9110, 10.7300, 30000) == PLUGIN_OK);
    s = settled();
    CHECK(s.phase == NAV_GUIDING && std::string(s.destination_name) == "Old Library" && !s.has_offer && s.has_next);
    // Ended in order and started anew: it goes on too, also when it was ended again before there was a fix.
    logged += noted();
    end(SIGTERM);
    run(argv[1], town, log);
    CHECK(now().phase == NAV_BROWSING);
    end(SIGTERM);
    run(argv[1], town, log);
    CHECK(fix(59.9110, 10.7300, 30000) == PLUGIN_OK);
    s = settled();
    CHECK(s.phase == NAV_GUIDING && std::string(s.destination_name) == "Old Library");
    // Turned on again later: it does not.
    end(SIGTERM);
    const std::string ended = std::string(getenv("TEST_TMPDIR")) + "/run/navigation/goes-on.ended";
    const timespec late[2] = {{::time(nullptr) - 121, 0}, {::time(nullptr) - 121, 0}};
    CHECK(::utimensat(AT_FDCWD, ended.c_str(), late, 0) == 0);
    run(argv[1], town, log);
    CHECK(fix(59.9110, 10.7300, 30000) == PLUGIN_OK && settled().phase == NAV_BROWSING);
    s = to("library");
    CHECK(start(s.preview) == PLUGIN_OK && now().phase == NAV_GUIDING);
    CHECK(ask<NavigationAnswer>(NavStop{}).reason == PLUGIN_OK);
    logged += noted();
    end(SIGTERM);
    run(argv[1], town, log);
    CHECK(fix(59.9110, 10.7300, 30000) == PLUGIN_OK && settled().phase == NAV_BROWSING);
    std::puts("PASS RT-11 a preview while guided; killed or started anew, guidance goes on with the next fix; stopped, or turned on again later, it does not");
    CHECK(preview(ask<NavPlaces>(NavPlacesAsk{}).kept[1].place.id) == PLUGIN_OK);   // without a search
    s = settled();
    CHECK(s.phase == NAV_PREVIEW && std::string(s.destination_name) == "Old Library" && s.kept[0]);
    CHECK(forget("", false) == PLUGIN_INVALID && forget("nowhere", false) == PLUGIN_NO_SUCH && forget("", true) == PLUGIN_OK && kept() == "*Hill Bakery; ");
    CHECK(forget(ask<NavPlaces>(NavPlacesAsk{}).kept[0].place.id, false) == PLUGIN_OK && kept() == "");
    CHECK(stat(places.c_str(), &of) == 0 && of.st_size == 0);
    logged += noted();
    end();
    std::ofstream(places) << "went\tnonsense\n";
    run(argv[1], town, log);
    CHECK(kept() == "" && stat((places + ".unreadable").c_str(), &of) == 0);
    std::puts("PASS RT-10 saved places and the last destinations are kept over a crash, readable to it alone; deleted, they are gone from the file; a broken file is put aside");

    end();
    std::ifstream in(log);
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    for (const char* secret : {"59.9", "10.7", "Northway", "Bakery", "bakery", "Harbour", "stelle", "Probstadt"}) CHECK(text.find(secret) == std::string::npos);
    std::printf("PASS RT-09 no network socket, and no position, road or place in its %zu bytes of log\n", logged + text.size());
    std::fflush(stdout);
    return 0;
}
