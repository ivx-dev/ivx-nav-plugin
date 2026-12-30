// The navigation process and its maps by region, with a server on this machine: maps_test PROCESS PACKAGES
// The two invented regions are regions.py's, packed by maps/package.py. The tool that knows whose a list is stands aside: `signed` is a first line here.
#include "NodeRef.hh"
#include "TipcMux.hh"
#include "lib/NavigationPlugin.hh"
#include "lib/ivx_plugin_codecs.hh"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace rt = ::theia::runtime;
namespace fs = std::filesystem;
using namespace system_navigation;
using namespace system_ivx_plugin;

static int process = 0;
static std::string tmp, own, packages;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); if (process > 0) (void)!std::system(("tail -n 20 " + tmp + "/log").c_str()),  kill(process, SIGKILL); std::_Exit(1); } } while (false)

struct Navigation { static constexpr const char* kNodeName = "navigation_plugin"; };
template <class Answer, class Request> static Answer ask(const Request& m) {
    rt::RemoteRef<Navigation, 0xD0495301u, 20u> navigation;
    for (int i = 0; i < 50 && !navigation.connect(100); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const auto r = rt::call<Answer>(navigation, m, 0, 2000);
    CHECK(r.tag == rt::CallTag::Reply);
    return r.reply;
}
template <size_t N> static void put(char (&to)[N], const std::string& from) { to[from.copy(to, N - 1)] = '\0'; }
static NavigationState now() { return ask<NavigationState>(NavigationNow{}); }
static NavMaps maps() { return ask<NavMaps>(NavMapsAsk{}); }
template <class M> static PluginReason region(const std::string& which) {
    M m{};
    put(m.region, which);
    return ask<NavMapsAnswer>(m).reason;
}
template <class M> static PluginReason search(const std::string& which) {      // of its search alone
    M m{};
    put(m.region, which), m.part = true;
    return ask<NavMapsAnswer>(m).reason;
}
static void fix(double latitude, double longitude) {
    NavFix m{};
    m.latitude = latitude, m.longitude = longitude, m.accuracy_m = 5, m.lasts_ms = 60000;
    CHECK(ask<NavigationAnswer>(m).reason == PLUGIN_OK);
}
static bool wait(const std::function<bool()>& what, int seconds = 20) {
    for (int i = 0; i < seconds * 50; ++i) {
        if (what()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    const auto m = maps();
    std::fprintf(stderr, "problem %d of '%s', looking %d\n", int(m.problem), m.problem_region, m.looking);
    for (size_t i = 0; i < m.map_count; ++i) std::fprintf(stderr, "  %s %s is %d, %u%%, shown %d chosen %d newer '%s'\n", m.map[i].region, m.map[i].version, int(m.map[i].is), m.map[i].percent, m.map[i].shown, m.map[i].chosen, m.map[i].newer);
    return false;
}
// A region as the panel has it; the disk's by its own.
static system_navigation_NavMap one(const std::string& which, bool disk = false) {
    const auto m = maps();
    for (size_t i = 0; i < m.map_count; ++i)
        if (m.map[i].region == which && !m.map[i].part && (m.map[i].is == NAV_MAP_ON_DISK) == disk) return m.map[i];
    return {};
}
static system_navigation_NavMap alone(const std::string& which) {      // the row of its search alone
    const auto m = maps();
    for (size_t i = 0; i < m.map_count; ++i)
        if (m.map[i].region == which && m.map[i].part) return m.map[i];
    return {};
}
static NavMapIs is(const std::string& which) { return one(which).is; }
static bool idle(NavMapsProblem problem) { const auto m = maps(); if (m.looking || m.problem != problem) return false; for (size_t i = 0; i < m.map_count; ++i) if (m.map[i].is == NAV_MAP_LOADING || m.map[i].is == NAV_MAP_CHECKING) return false; return true; }
static std::string text(const std::string& f) { std::ifstream in(f, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
static void write(const std::string& f, const std::string& what) { std::ofstream(f, std::ios::binary) << what; }

// ---- The server: files, parts of them, and what goes wrong with them.
struct Server {
    struct How { size_t cut = 0; int status = 0; std::string to; int slow = 0; bool parts = true; };   // cut: after so many bytes; slow: ms for 64 kB
    std::map<std::string, std::string> files;
    std::map<std::string, How> how;
    std::vector<std::string> asked, asked_whole;       // "/file from"; as it was asked
    std::mutex mutex;
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), port = 0;
    std::thread thread;
    std::atomic<bool> up{true};

    Server() {
        sockaddr_in a{};
        a.sin_family = AF_INET, a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t n = sizeof a;
        CHECK(!bind(fd, reinterpret_cast<sockaddr*>(&a), n) && !listen(fd, 8) && !getsockname(fd, reinterpret_cast<sockaddr*>(&a), &n));
        port = ntohs(a.sin_port);
        thread = std::thread([this] { for (int c; (c = accept4(fd, nullptr, nullptr, SOCK_CLOEXEC)) >= 0; close(c)) if (up) serve(c); });
    }
    ~Server() { shutdown(fd, SHUT_RDWR), thread.join(), close(fd); }
    std::string url(const std::string& path = "") const { return "http://127.0.0.1:" + std::to_string(port) + path; }
    void serve(int c) {
        std::string in;
        char b[4096];
        for (ssize_t k; in.find("\r\n\r\n") == in.npos && (k = read(c, b, sizeof b)) > 0;) in.append(b, size_t(k));
        std::string path = in.substr(4, in.find(' ', 4) - 4);
        const size_t range = in.find("Range: bytes=");
        How h;
        std::string body;
        size_t from = 0;
        bool there = false;
        {
            const std::lock_guard lock(mutex);
            h = how[path];                             // of a link, with its number; its file is there without
            asked_whole.push_back(path);
            path = path.substr(0, path.find('?'));
            if (range != in.npos && h.parts) from = std::strtoul(in.c_str() + range + 13, nullptr, 10);
            asked.push_back(path + " " + std::to_string(from));
            there = files.count(path);
            if (there) body = files[path];
        }
        std::string out;
        if (h.status) out = "HTTP/1.1 " + std::to_string(h.status) + " So\r\nContent-Length: 0\r\nConnection: close\r\n" + (h.to.empty() ? "" : "Location: " + h.to + "\r\n") + "\r\n";
        else if (!there) out = "HTTP/1.1 404 No\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        else out = "HTTP/1.1 " + std::string(from ? "206 Part" : "200 OK") + "\r\nContent-Length: " + std::to_string(body.size() - from) + "\r\nConnection: close\r\n\r\n";
        send(c, out.data(), out.size(), MSG_NOSIGNAL);
        if (h.status || !there) return;
        const size_t end = h.cut ? std::min(body.size(), from + h.cut) : body.size();
        for (size_t at = from; at < end;) {
            const ssize_t k = send(c, body.data() + at, std::min<size_t>(65536, end - at), MSG_NOSIGNAL);
            if (k <= 0) return;
            at += size_t(k);
            if (h.slow) std::this_thread::sleep_for(std::chrono::milliseconds(h.slow));
        }
    }
    size_t count() { const std::lock_guard lock(mutex); return asked.size(); }
    std::vector<std::string> since(size_t n) { const std::lock_guard lock(mutex); return {asked.begin() + long(n), asked.end()}; }
    void set(const std::string& path, How h) { const std::lock_guard lock(mutex); how[path] = h; }
    void file(const std::string& path, const std::string& what) { const std::lock_guard lock(mutex); files[path] = what; }
};

static Server* server;

// What the car's software answers of the ground station's depot (ivx-hmi market/README.md, --assets): a line there, a line back.
struct Station {
    std::string catalogue;                             // the answer to "catalog"; empty: it hangs up
    std::string why;                                   // of a link: it is refused for this
    std::vector<std::string> asked;                    // "NAME VERSION FILE"
    int links = 0;
    std::mutex mutex;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    std::thread thread;
    explicit Station(const std::string& at) {
        sockaddr_un a{};
        a.sun_family = AF_UNIX;
        at.copy(a.sun_path, sizeof a.sun_path - 1);
        CHECK(!bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) && !listen(fd, 8));
        thread = std::thread([this] { for (int c; (c = accept4(fd, nullptr, nullptr, SOCK_CLOEXEC)) >= 0; close(c)) serve(c); });
    }
    ~Station() { shutdown(fd, SHUT_RDWR), thread.join(), close(fd); }
    void serve(int c) {
        std::string in, out;
        for (char b; (in.empty() || in.back() != '\n') && read(c, &b, 1) == 1;) in += b;
        const auto word = [&](const std::string& key) { const size_t at = in.find("\"" + key + "\": \""); return at == in.npos ? "" : in.substr(at + key.size() + 5, in.find('"', at + key.size() + 5) - at - key.size() - 5); };
        {
            const std::lock_guard lock(mutex);
            if (word("do") == "catalog") out = catalogue;
            else if (asked.push_back(word("name") + " " + word("version") + " " + word("file")); !why.empty()) out = "{\"done\": false, \"why\": \"" + why + "\", \"said\": \"no\"}";
            else out = "{\"done\": true, \"url\": \"" + server->url("/depot/" + word("file") + "?link=" + std::to_string(++links)) + "\", \"ca\": \"\"}";
        }
        out += "\n";
        if (out.size() > 1) (void)!send(c, out.data(), out.size(), MSG_NOSIGNAL);
    }
    void says(const std::string& what) { const std::lock_guard lock(mutex); catalogue = what; }
    void refuses(const std::string& what) { const std::lock_guard lock(mutex); why = what; }
    int made() { const std::lock_guard lock(mutex); return links; }
    std::vector<std::string> since(size_t n) { const std::lock_guard lock(mutex); return {asked.begin() + long(n), asked.end()}; }
};

// What the list says of a package, from the .json that maps/package.py wrote; `more` replaces of it.
static std::string entry(const std::string& name, std::vector<std::pair<std::string, std::string>> more = {}) {
    std::string e = text(packages + "/" + name + ".json");
    CHECK(!e.empty());
    for (const auto& [key, value] : more) {
        const size_t at = e.find("\"" + key + "\": ");
        CHECK(at != e.npos);
        const size_t from = at + key.size() + 4, to = e.find_first_of(",\n", from);
        e.replace(from, to - from, value);
    }
    return e;
}
static int number = 0;
static std::string list(const std::vector<std::string>& entries, const std::string& until = "2099-01-01", int its = 0, const std::string& hosts = "", const std::vector<std::string>& searches = {}) {
    std::string all, more;
    for (const auto& e : entries) all += (all.empty() ? "" : ", ") + e;
    for (const auto& e : searches) more += (more.empty() ? ", \"searches\": [" : ", ") + e;
    return "{\"schema\": 1, \"number\": " + std::to_string(its ? its : ++number) + ", \"valid_until\": \"" + until + "\", \"hosts\": [" + hosts + "], \"maps\": [" + all + "]" + more + (more.empty() ? "" : "]") + "}";
}
static void offer(const std::string& json, const std::string& key = "OURS", const std::string& type = "ivx-maps", const std::string& name = "maps-20260101") {
    server->file("/maps.mender", key + "\n" + type + "\n" + name + "\n" + json);
}
static NavMapsProblem look() {
    CHECK(ask<NavMapsAnswer>(NavMapsLook{}).reason == PLUGIN_OK);
    CHECK(wait([] { return !maps().looking; }));
    return maps().problem;
}
static void load(const std::string& which) { CHECK(region<NavMapLoad>(which) == PLUGIN_OK); }

static void run(const char* program, const std::string& disk, const std::string& folder, int free = 1) {
    const std::string config = tmp + "/navigation.json";
    write(config, "{ \"package\": \"system.navigation\", \"nodes\": { \"navigation_plugin\": { \"maps\": \"" + disk + "\", \"own_maps\": \"" + folder + "\", \"maps_depot\": \"" + tmp + "/depot.sock\", \"maps_market\": \"" + tmp + "/maps.json\", \"maps_trust\": \"" + tmp +
                      "/trust\", \"maps_tool\": \"" + tmp + "/tool\", \"maps_free_mb\": " + std::to_string(free) + ", \"maps_again_ms\": 100 } } }");
    setenv("THEIA_CONFIG", config.c_str(), 1);
    process = fork();
    if (!process) {
        umask(077);
        const int out = open((tmp + "/log").c_str(), O_CREAT | O_APPEND | O_WRONLY, 0600);
        dup2(out, 1), dup2(out, 2);
        execl(program, program, nullptr);
        std::_Exit(127);
    }
}
static void end(int how = SIGTERM) { kill(process, how), waitpid(process, nullptr, 0), process = 0; }
static std::string inside() {                          // what is in the plugin's folder, but for what is hidden
    std::string all;
    std::vector<std::string> names;
    for (const auto& f : fs::directory_iterator(own)) if (f.path().filename().string()[0] != '.') names.push_back(f.path().filename());
    std::sort(names.begin(), names.end());
    for (const auto& n : names) all += (all.empty() ? "" : " ") + n;
    return all;
}
static std::string searches() {                        // the searches alone, which an older plugin does not see
    std::string all;
    for (const auto& f : fs::directory_iterator(own)) if (f.path().filename().string().rfind(".search-", 0) == 0) all += f.path().filename().string();
    return all;
}
static std::string found(const char* what) {
    NavSearch m{};
    put(m.query, what);
    CHECK(ask<NavigationAnswer>(m).reason == PLUGIN_OK && wait([] { return now().found; }));
    return now().results_count ? now().results[0].name : "";
}

int main(int, char** argv) {
    rt::TipcMux mux;
    rt::set_process_mux(&mux);
    mux.start();
    packages = fs::absolute(argv[2]);
    const std::string program = fs::absolute(argv[1]);
    tmp = ".", own = tmp + "/own";                     // short: a path of the state has 95 letters
    CHECK(chdir(getenv("TEST_TMPDIR")) == 0);
    CHECK(mkdir(own.c_str(), 0750) == 0 && chmod(own.c_str(), 02750) == 0);
    for (const char* f : {"/trust", "/state", "/state/navigation", "/run", "/run/navigation"}) fs::create_directories(tmp + f);
    setenv("IVX_PLUGIN_STATE", (tmp + "/state").c_str(), 1), setenv("IVX_PLUGIN_RUN", (tmp + "/run").c_str(), 1);
    write(tmp + "/trust/release.pem", "OURS\n"), write(tmp + "/trust/spare.pem", "SPARE\n");
    write(tmp + "/tool", R"sh(#!/bin/sh
case $1 in
  validate) [ "$(sed -n 1p "$2")" = "$(cat "$4")" ] ;;
  read) printf 'Mender Artifact:\n  Name: %s\n\nUpdates:\n  - Type: %s\n' "$(sed -n 3p "$3")" "$(sed -n 2p "$3")" ;;
  dump) sed 1,3d "$4" > "$3/maps.json" ;;
esac
)sh");
    chmod((tmp + "/tool").c_str(), 0700);
    Server its;
    server = &its;
    const std::string town = text(packages + "/town-2026-01-01.ivxmap"), later = text(packages + "/town-2026-02-02.ivxmap"), village = text(packages + "/village-2026-01-01.ivxmap");
    CHECK(town.size() > (10u << 20) && later.size() > (1u << 20) && village.size() > (5u << 20));
    its.file("/town-2026-01-01.ivxmap", town), its.file("/town-2026-02-02.ivxmap", later), its.file("/village-2026-01-01.ivxmap", village);

    // ---- The car's software is older: no folder. It is said, and nothing breaks.
    write(tmp + "/maps.json", "{\"server\": \"" + its.url("/") + "\"}");
    run(program.c_str(), "/nowhere", tmp + "/missing");
    CHECK(maps().problem == NAV_MAPS_NO_FOLDER && maps().map_count == 0 && look() == NAV_MAPS_NO_FOLDER && region<NavMapLoad>("town") == PLUGIN_REFUSED && !now().maps[0]);
    end();
    std::puts("PASS MP-01 without its folder it says that the car's software comes first");

    // ---- Nothing is asked of anybody before a person presses.
    run(program.c_str(), "/nowhere", own);
    fix(59.9110, 10.7300);
    CHECK(maps().map_count == 0 && maps().problem == NAV_MAPS_NO_PROBLEM && !maps().listed);
    std::this_thread::sleep_for(std::chrono::milliseconds(700));
    CHECK(its.count() == 0 && region<NavMapLoad>("town") == PLUGIN_REFUSED && its.count() == 0);
    std::puts("PASS MP-02 nothing is fetched before a press");

    // ---- Whose the list is.
    const auto good = list({entry("town-2026-01-01"), entry("village-2026-01-01")});
    offer(good, "SOMEBODY");
    CHECK(look() == NAV_MAPS_REFUSED);
    offer(good, "OURS", "ivx-marketplace");
    CHECK(look() == NAV_MAPS_REFUSED);
    offer(good, "OURS", "ivx-maps", "nina-car-1");
    CHECK(look() == NAV_MAPS_REFUSED);
    offer("{\"schema\": 1}");
    CHECK(look() == NAV_MAPS_REFUSED && maps().map_count == 0);
    its.set("/maps.mender", {0, 302, its.url("/other"), 0, true});
    CHECK(look() == NAV_MAPS_REFUSED);
    its.set("/maps.mender", {});
    its.up = false;
    CHECK(look() == NAV_MAPS_NOT_REACHED);
    its.up = true;
    offer(good, "SPARE");
    CHECK(look() == NAV_MAPS_NO_PROBLEM && maps().map_count == 2 && is("town") == NAV_MAP_OFFERED && is("village") == NAV_MAP_OFFERED && std::string(one("town").name) == "Town");
    CHECK(one("town").size_mb == (town.size() + (1 << 20) - 1) >> 20 && std::strstr(one("town").attribution, "OpenStreetMap"));
    offer(list({entry("town-2026-01-01")}, "2099-01-01", 0));
    number = 1;
    CHECK(look() == NAV_MAPS_NO_PROBLEM);
    offer(list({entry("village-2026-01-01")}, "2099-01-01", 1));
    CHECK(look() == NAV_MAPS_REFUSED && is("town") == NAV_MAP_OFFERED);       // an older one of ours, given again
    number = 2;
    std::puts("PASS MP-03 a list of another key, kind, name or form, one sent elsewhere and an older one are refused; the fleet's two keys are taken");

    // ---- Past its day.
    offer(list({entry("town-2026-01-01"), entry("village-2026-01-01")}, "2020-01-01"));
    CHECK(look() == NAV_MAPS_ENDED);
    load("town");
    CHECK(maps().problem == NAV_MAPS_ENDED && is("town") == NAV_MAP_OFFERED);
    offer(list({entry("town-2026-01-01"), entry("village-2026-01-01")}));
    CHECK(look() == NAV_MAPS_NO_PROBLEM);

    // ---- A break in the middle: it goes on by itself, from where it was.
    auto from = its.count();
    its.set("/town-2026-01-01.ivxmap", {5u << 20, 0, "", 2, true});
    load("town");
    CHECK(region<NavMapLoad>("village") == PLUGIN_REFUSED);                   // one at a time
    CHECK(wait([] { return is("town") == NAV_MAP_LOADING && one("town").percent > 5; }) && !now().maps[0] && inside() == "");
    CHECK(wait([] { return is("town") == NAV_MAP_HERE; }));
    auto asked = its.since(from);
    CHECK(asked.size() == 3 && asked[0] == "/town-2026-01-01.ivxmap 0" && asked[1] == "/town-2026-01-01.ivxmap " + std::to_string(5 << 20) && asked[2] == "/town-2026-01-01.ivxmap " + std::to_string(10 << 20));
    CHECK(inside() == "current town-2026-01-01" && fs::read_symlink(own + "/current") == "town-2026-01-01" && one("town").shown && one("town").chosen);
    CHECK(std::string(now().maps) == own + "/town-2026-01-01" && found("old lib") == "Old Library");
    CHECK(maps().problem == NAV_MAPS_NO_PROBLEM && !fs::exists(own + "/.loading"));
    for (const char* of : {"", "/tiles.pmtiles", "/share", "/share/styles/3d", "/share/styles/3d/style.json"}) {   // who draws it is another user, of the folder's group
        struct stat is {};
        CHECK(stat((own + "/town-2026-01-01" + of).c_str(), &is) == 0 && (is.st_mode & 0777) == (S_ISDIR(is.st_mode) ? 0750 : 0640) && (!S_ISDIR(is.st_mode) || is.st_mode & S_ISGID));
    }
    its.set("/town-2026-01-01.ivxmap", {});
    std::puts("PASS MP-04 a load that is cut goes on from where it was; then the map is there, its names are found, and nothing of it was used before");

    // ---- Ended in the middle, by a stop of the car: the next start goes on, without a press.
    from = its.count();
    its.set("/village-2026-01-01.ivxmap", {0, 0, "", 40, true});
    load("village");
    CHECK(wait([] { return one("village").percent > 85; }));
    end();
    CHECK(fs::exists(own + "/.loading/at") && inside() == "current town-2026-01-01");
    its.set("/village-2026-01-01.ivxmap", {});
    run(program.c_str(), "/nowhere", own);
    CHECK(wait([] { return is("village") == NAV_MAP_HERE; }));
    asked = its.since(from);
    CHECK(asked.size() == 2 && asked[0] == "/village-2026-01-01.ivxmap 0" && std::stoul(asked[1].substr(asked[1].find(' '))) >= 4000000);
    CHECK(inside() == "current town-2026-01-01 village-2026-01-01" && one("town").chosen && !one("village").chosen);
    std::puts("PASS MP-05 after a new start it goes on from the last block, with the same files");

    // ---- Which one it is: where the car is; else the chosen one. Not while a way is looked at or guided.
    CHECK(one("town").shown && !one("village").shown);
    fix(60.9110, 10.7300);
    CHECK(one("village").shown && std::string(now().maps) == own + "/village-2026-01-01");
    fix(59.9110, 10.7300);
    CHECK(one("town").shown);
    fix(10, 10);
    CHECK(one("town").shown && region<NavMapChoose>("village") == PLUGIN_OK && one("village").shown && one("village").chosen && region<NavMapChoose>("nowhere") == PLUGIN_NO_SUCH);
    fix(59.9110, 10.7300);
    CHECK(one("town").shown && one("village").chosen);                        // where the car is comes first
    CHECK(found("library") == "Old Library");
    NavPreviewAsk to{};
    put(to.place, now().results[0].id);
    CHECK(ask<NavigationAnswer>(to).reason == PLUGIN_OK && wait([] { return !now().planning; }) && now().phase == NAV_PREVIEW);
    NavStart start{};
    start.preview = now().preview;
    CHECK(ask<NavigationAnswer>(start).reason == PLUGIN_OK && now().phase == NAV_GUIDING && std::string(now().data_version) == "town 2026-01-01");
    CHECK(region<NavMapRemove>("town") == PLUGIN_REFUSED && maps().problem == NAV_MAPS_GUIDING && std::string(maps().problem_region) == "town" && fs::exists(own + "/town-2026-01-01/version"));
    fix(60.9110, 10.7300);
    CHECK(one("town").shown && now().phase == NAV_GUIDING);
    CHECK(ask<NavigationAnswer>(NavStop{}).reason == PLUGIN_OK && one("village").shown);     // the way is over: now it is where the car is
    std::puts("PASS MP-06 the map is that of where the car is, else the chosen one, and stays while a way is on it; it is not removed under the guidance");

    // ---- What came is wrong: thrown away, and the map that is there works on.
    fix(59.9110, 10.7300);
    std::string bad = later;
    bad[bad.size() / 2] = char(bad[bad.size() / 2] ^ 1);
    its.file("/town-2026-02-02.ivxmap", bad);
    offer(list({entry("town-2026-02-02"), entry("village-2026-01-01")}));
    CHECK(look() == NAV_MAPS_NO_PROBLEM && std::string(one("town").newer) == "2026-02-02" && is("town") == NAV_MAP_HERE);
    const auto still = [&] { return is("town") == NAV_MAP_HERE && one("town").shown && found("old lib") == "Old Library" && !fs::exists(own + "/.loading") && inside() == "current town-2026-01-01 village-2026-01-01"; };
    load("town");
    CHECK(wait([] { return idle(NAV_MAPS_BROKEN); }) && still());
    its.file("/town-2026-02-02.ivxmap", later.substr(0, later.size() - 3));   // shorter: more is waited for, until a person ends it
    load("town");
    CHECK(wait([] { return maps().problem == NAV_MAPS_NOT_REACHED; }) && ask<NavMapsAnswer>(NavMapStop{}).reason == PLUGIN_OK && wait([] { return is("town") == NAV_MAP_STOPPED; }) && one("town").shown);
    CHECK(region<NavMapRemove>("town") == PLUGIN_OK && still());              // what came of it, and not the map
    its.file("/town-2026-02-02.ivxmap", later + "more");
    load("town");
    CHECK(wait([] { return idle(NAV_MAPS_BROKEN); }) && still());
    its.file("/town-2026-02-02.ivxmap", later);
    offer(list({entry("town-2026-02-02", {{"sha256", "\"" + std::string(64, '0') + "\""}})}));
    CHECK(look() == NAV_MAPS_NO_PROBLEM);
    load("town");
    CHECK(wait([] { return idle(NAV_MAPS_BROKEN); }) && still());
    offer(list({entry("town-2026-02-02", {{"version", "\"2026-03-03\""}})}));  // the package is another day's than the list says
    CHECK(look() == NAV_MAPS_NO_PROBLEM);
    load("town");
    CHECK(wait([] { return idle(NAV_MAPS_BROKEN); }) && still());
    offer(list({entry("town-2026-02-02", {{"unpacked", "1000"}})}));
    CHECK(look() == NAV_MAPS_NO_PROBLEM);
    load("town");
    CHECK(wait([] { return idle(NAV_MAPS_BROKEN); }) && still());
    std::puts("PASS MP-07 a changed byte, more or fewer, another sum, another day, more inside than was said: thrown away, and the map that was there works on");

    // ---- No room, and what the server does not have.
    offer(list({entry("town-2026-02-02", {{"unpacked", "1000000000000"}})}));
    CHECK(look() == NAV_MAPS_NO_PROBLEM);
    from = its.count();
    load("town");
    CHECK(wait([] { return idle(NAV_MAPS_NO_ROOM); }) && maps().needs_mb > 950000 && maps().has_mb < maps().needs_mb && its.count() == from && one("town").shown);
    CHECK(region<NavMapRemove>("town") == PLUGIN_OK && still());
    its.set("/town-2026-02-02.ivxmap", {0, 404, "", 0, true});
    offer(list({entry("town-2026-02-02"), entry("village-2026-01-01")}));
    CHECK(look() == NAV_MAPS_NO_PROBLEM);
    load("town");
    CHECK(wait([] { return idle(NAV_MAPS_NOT_THERE); }));
    CHECK(region<NavMapRemove>("town") == PLUGIN_OK && still());
    its.set("/town-2026-02-02.ivxmap", {0, 302, "https://192.0.2.1/x", 0, true});    // to a host that the list does not name: nobody there is asked
    load("town");
    CHECK(wait([] { return idle(NAV_MAPS_REFUSED); }) && region<NavMapRemove>("town") == PLUGIN_OK);
    std::puts("PASS MP-08 no room: it says how much, and asks for nothing; a file that is not there, or sent elsewhere: said");

    // ---- Stopped by a person, and gone on with; a server that knows no parts. The newer one takes the place of the older.
    from = its.count();
    its.set("/town-2026-02-02.ivxmap", {0, 0, "", 60, false});
    load("town");
    CHECK(wait([] { return is("town") == NAV_MAP_LOADING && one("town").percent > 20; }));
    CHECK(ask<NavMapsAnswer>(NavMapStop{}).reason == PLUGIN_OK && wait([] { return is("town") == NAV_MAP_STOPPED; }) && ask<NavMapsAnswer>(NavMapStop{}).reason == PLUGIN_REFUSED);
    end(), run(program.c_str(), "/nowhere", own), fix(59.9110, 10.7300);
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    CHECK(is("town") == NAV_MAP_STOPPED && its.count() == from + 1);          // a stop stays one
    its.set("/town-2026-02-02.ivxmap", {0, 0, "", 0, false});
    load("town");
    CHECK(wait([] { return is("town") == NAV_MAP_HERE && std::string(one("town").version) == "2026-02-02"; }));
    CHECK(wait([] { return inside() == "current town-2026-02-02 village-2026-01-01"; }) && one("town").shown && std::string(now().maps) == own + "/town-2026-02-02" && !one("town").newer[0]);
    std::puts("PASS MP-09 stopped, it stays so over a new start and goes on at a press, also from a server that sends all again; the newer map takes the older's place");

    // ---- Removed; and a disk's map, which is on the car and is not ours.
    CHECK(region<NavMapRemove>("town") == PLUGIN_OK && is("town") == NAV_MAP_OFFERED && one("village").shown && region<NavMapRemove>("town") == PLUGIN_NO_SUCH);
    CHECK(wait([] { for (const auto& f : fs::directory_iterator(own)) if (f.path().filename().string().rfind(".gone", 0) == 0) return false; return true; }) && fs::exists(own + "/village-2026-01-01/version"));
    end();
    fs::create_directories(tmp + "/disk/town");
    fs::copy(own + "/village-2026-01-01", tmp + "/disk/town", fs::copy_options::recursive);
    write(tmp + "/disk/town/version", "town 2025-01-01\n");
    fs::create_directory_symlink("town", tmp + "/disk/current");
    run(program.c_str(), tmp + "/disk/current", own);
    CHECK(one("village").shown && one("village").chosen && region<NavMapChoose>("") == PLUGIN_OK);
    CHECK(one("town", true).is == NAV_MAP_ON_DISK && one("town", true).shown && std::string(now().maps) == tmp + "/disk/current");    // no position, none chosen: the disk's
    CHECK(region<NavMapRemove>("town") == PLUGIN_NO_SUCH && fs::exists(tmp + "/disk/town/version") && is("town") == NAV_MAP_OFFERED);          // and the list has a newer one
    CHECK(region<NavMapChoose>("village") == PLUGIN_OK && one("village").shown && region<NavMapRemove>("village") == PLUGIN_OK && one("town", true).shown && inside() == "");
    std::puts("PASS MP-10 one is removed and another taken; a disk's map is on the car, comes before ours, and is not removed");

    // ---- The search alone, for a map that is there: here the disk's, of 2025-01-01.
    for (const char* v : {"2026-01-15", "2026-01-16", "2026-01-20", "2026-03-03"}) its.file("/town-search-" + std::string(v) + ".ivxmap", text(packages + "/town-search-" + v + ".ivxmap"));
    const auto offers = [&](const std::string& e) { offer(list({}, "2099-01-01", 0, "", {e})); return look(); };
    const std::string newer = "town-search-2026-01-20", its20 = "/" + newer + ".ivxmap", sound20 = text(packages + its20);
    CHECK(offers(entry("town-search-2026-03-03")) == NAV_MAPS_NO_PROBLEM && alone("town").is == NAV_MAP_UNKNOWN);      // for a map that is not here
    from = its.count();
    CHECK(search<NavMapLoad>("town") == PLUGIN_OK && maps().problem == NAV_MAPS_NO_FIT && maps().problem_part && its.count() == from);
    const auto as = [&] { return searches() == "" && !fs::exists(own + "/.loading") && found("old lib") == "Old Library" && !one("town", true).search[0] && one("town", true).shown; };
    const auto thrown = [&] { CHECK(search<NavMapLoad>("town") == PLUGIN_OK); return wait([] { return idle(NAV_MAPS_BROKEN) && maps().problem_part && std::string(maps().problem_region) == "town"; }) && as(); };
    CHECK(offers(entry("town-search-2026-01-16")) == NAV_MAPS_NO_PROBLEM && alone("town").is == NAV_MAP_OFFERED && thrown());      // whole by its sums, and no index
    CHECK(offers(entry(newer, {{"version", "\"2026-01-21\""}})) == NAV_MAPS_NO_PROBLEM && thrown());                              // of another day than the list says
    std::string other = entry(newer);
    other.replace(other.find("2026-01-01\""), 10, "2026-01-02");
    CHECK(offers(other) == NAV_MAPS_NO_PROBLEM && thrown());                                                                      // for other maps than the list says
    CHECK(offers(entry(newer)) == NAV_MAPS_NO_PROBLEM && alone("town").is == NAV_MAP_OFFERED && std::string(alone("town").version) == "2026-01-20" && alone("town").size_mb == 1 && as());
    std::string wrong = sound20;
    wrong[wrong.size() / 2] = char(wrong[wrong.size() / 2] ^ 1);
    its.file(its20, wrong);
    CHECK(thrown());
    its.file(its20, sound20);
    its.up = false;                                                          // the server is gone meanwhile; stopped, and what came of it thrown away
    CHECK(search<NavMapLoad>("town") == PLUGIN_OK && wait([] { return maps().problem == NAV_MAPS_NOT_REACHED; }) && alone("town").is == NAV_MAP_LOADING && one("town", true).is == NAV_MAP_ON_DISK);
    CHECK(ask<NavMapsAnswer>(NavMapStop{}).reason == PLUGIN_OK && wait([] { return alone("town").is == NAV_MAP_STOPPED; }) && region<NavMapRemove>("town") == PLUGIN_NO_SUCH);
    CHECK(search<NavMapRemove>("town") == PLUGIN_OK && as() && alone("town").is == NAV_MAP_OFFERED);
    its.up = true;
    std::puts("PASS MP-13 a search alone: offered only for a map that is here; a broken one, one that is no index, of another day or for other maps is thrown away, and the search stays");

    CHECK(search<NavMapLoad>("town") == PLUGIN_OK && wait([] { return std::string(one("town", true).search) == "2026-01-20"; }));
    CHECK(searches() == ".search-town-2026-01-20" && inside() == "" && found("old lib") == "Newer Library" && alone("town").is == NAV_MAP_UNKNOWN && maps().problem == NAV_MAPS_NO_PROBLEM);
    CHECK(std::string(one("town", true).version) == "2025-01-01" && one("town", true).shown && std::string(now().maps) == tmp + "/disk/current" && !fs::exists(own + "/.loading"));     // the map is the one that it was
    CHECK(search<NavMapRemove>("town") == PLUGIN_NO_SUCH && offers(entry("town-search-2026-01-15")) == NAV_MAPS_NO_PROBLEM && alone("town").is == NAV_MAP_UNKNOWN);       // an older one
    end(), run(program.c_str(), tmp + "/disk/current", own), fix(59.9110, 10.7300);
    CHECK(found("old lib") == "Newer Library");
    offer(list({entry("town-2026-01-01")}));                                 // a map that it fits too, then a newer one, which has a search of its own
    CHECK(look() == NAV_MAPS_NO_PROBLEM);
    load("town");
    CHECK(wait([] { return is("town") == NAV_MAP_HERE; }) && region<NavMapChoose>("town") == PLUGIN_OK && one("town").shown && std::string(one("town").search) == "2026-01-20" && found("old lib") == "Newer Library");
    its.set("/town-2026-02-02.ivxmap", {});
    offer(list({entry("town-2026-02-02")}));
    CHECK(look() == NAV_MAPS_NO_PROBLEM);
    load("town");
    CHECK(wait([] { return std::string(one("town").version) == "2026-02-02" && one("town").shown; }) && !one("town").search[0] && found("old lib") == "Old Library");
    CHECK(searches() == ".search-town-2026-01-20" && region<NavMapRemove>("town") == PLUGIN_OK && one("town", true).shown && found("old lib") == "Newer Library");         // the disk's has it still
    end(), run(program.c_str(), "/nowhere", own), fix(59.9110, 10.7300);     // the disk is away for once: nothing goes by itself
    CHECK(searches() == ".search-town-2026-01-20" && one("town", true).is == NAV_MAP_UNKNOWN);
    offer(list({entry("town-2026-01-01")}));
    CHECK(look() == NAV_MAPS_NO_PROBLEM);
    load("town");
    CHECK(wait([] { return is("town") == NAV_MAP_HERE; }) && found("old lib") == "Newer Library");
    CHECK(region<NavMapRemove>("town") == PLUGIN_OK && searches() == "" && inside() == "");
    offer(list({entry("town-2026-01-01")}, "2099-01-01", 0, "", {entry("town-search-2026-01-15")}));
    CHECK(look() == NAV_MAPS_NO_PROBLEM);
    load("town");
    CHECK(wait([] { return is("town") == NAV_MAP_HERE; }) && search<NavMapLoad>("town") == PLUGIN_OK && wait([] { return std::string(one("town").search) == "2026-01-15"; }) && found("old lib") == "New Library");
    CHECK(offers(entry(newer)) == NAV_MAPS_NO_PROBLEM && search<NavMapLoad>("town") == PLUGIN_OK && wait([] { return std::string(one("town").search) == "2026-01-20"; }));       // a newer one takes its place
    CHECK(searches() == ".search-town-2026-01-20" && found("old lib") == "Newer Library" && region<NavMapRemove>("town") == PLUGIN_OK && searches() == "" && inside() == "");
    std::puts("PASS MP-14 it is used with the maps that it fits, over a new start, and not with a newer one; the map stays as it was; it is removed with the last that it fits");
    end();

    // ---- The change-over. Until the station's depot has answered, the list goes on: no socket was there until now, and here it says that there is none.
    Station depot(tmp + "/depot.sock");
    const std::string none = "{\"done\": false, \"why\": \"no_depot\", \"said\": \"no\"}", away = "{\"done\": false, \"why\": \"refused\", \"said\": \"no\"}";
    depot.says(none);
    run(program.c_str(), "/nowhere", own), fix(59.9110, 10.7300);
    offer(list({entry("town-2026-01-01")}));
    CHECK(look() == NAV_MAPS_NO_PROBLEM && is("town") == NAV_MAP_OFFERED && is("village") == NAV_MAP_UNKNOWN);
    offer(list({entry("village-2026-01-01")}));
    from = its.count();
    for (const std::string& answer : {away, std::string(), std::string("no JSON"), std::string("{}"), std::string("{\"done\": true}"), std::string("{\"done\": true, \"assets\": {}}")}) {
        depot.says(answer);
        CHECK(look() == NAV_MAPS_NOT_REACHED && is("town") == NAV_MAP_OFFERED && its.count() == from && !fs::exists(own + "/.depot.json"));
    }
    // An asset, as the depot has it, and its small signed file with the server.
    const auto asset = [&](const std::string& name, std::vector<std::pair<std::string, std::string>> its_own = {}, std::vector<std::pair<std::string, std::string>> its_signed = {}, const std::string& key = "OURS", std::string called = "") {
        const std::string said = entry(name, its_own), field = [&] { return std::string(name.find("-search-") == name.npos ? "map" : "search"); }();
        const auto of = [&](const std::string& what) { const size_t at = said.find("\"" + what + "\": ") + what.size() + 4; return said.substr(at, said.find_first_of(",\n}", at) - at); };
        const std::string is = of("region").substr(1, of("region").size() - 2) + (field == "map" ? "" : "-search"), version = of("version").substr(1, of("version").size() - 2);
        std::string digits;
        for (char c : version) if (std::isdigit(c)) digits += c;
        const std::string file = "maps-" + digits + "-" + is;
        its.file("/depot/" + file + ".mender", key + "\nivx-maps\n" + (called.empty() ? file : called) + "\n{\"schema\": 2, \"maps\": [" + (field == "map" ? entry(name, its_signed) : "") + "], \"searches\": [" + (field == "map" ? "" : entry(name, its_signed)) + "]}");
        its.file("/depot/" + name + ".ivxmap", text(packages + "/" + name + ".ivxmap"));
        return "{\"schema\": 1, \"kind\": \"map\", \"name\": \"" + is + "\", \"version\": \"" + version + "\", \"machine\": \"any\", \"state\": \"released\", \"about\": {\"part\": \"" + field + "\", \"region\": " + of("region") +
               ", \"name\": " + of("name") + ", \"unpacked\": " + of("unpacked") + ", \"attribution\": " + of("attribution") + (field == "map" ? "" : ", \"fits\": [\"2025-01-01\", \"2026-01-01\"]") +
               "}, \"signed\": {\"file\": \"" + file + ".mender\"}, \"blob\": {\"file\": " + of("file") + ", \"size\": " + of("size") + ", \"sha256\": " + of("sha256") + "}}";
    };
    const auto says = [&](const std::vector<std::string>& assets) {
        std::string all;
        for (const auto& a : assets) all += (all.empty() ? "" : ", ") + a;
        depot.says("{\"done\": true, \"assets\": [" + all + "]}");
        return look();
    };
    CHECK(says({asset("town-2026-01-01"), asset("town-2026-02-02"), "7", "{}", "{\"about\": {}, \"blob\": {}}", asset("village-2026-01-01", {{"sha256", "\"x\""}})}) == NAV_MAPS_NO_PROBLEM);
    CHECK(is("town") == NAV_MAP_OFFERED && std::string(one("town").version) == "2026-02-02" && std::string(one("town").name) == "Town" && is("village") == NAV_MAP_UNKNOWN && maps().map_count == 1);
    CHECK(its.count() == from && !fs::exists(own + "/.index.json") && maps().listed && !maps().list_until[0]);
    for (const std::string& answer : {none, away}) {                         // and from now on the list counts for nothing, over a new start too
        depot.says(answer);
        CHECK(look() == NAV_MAPS_NOT_REACHED && is("town") == NAV_MAP_OFFERED && its.count() == from);
    }
    end(), run(program.c_str(), "/nowhere", own), fix(59.9110, 10.7300);
    CHECK(std::string(one("town").version) == "2026-02-02" && look() == NAV_MAPS_NOT_REACHED && its.count() == from);
    std::puts("PASS MP-15 without a depot the signed list goes on; once the depot has answered only that counts; what is wrong in an answer is passed over, and one that is none changes nothing");

    // ---- What the depot says is nobody's signature: the small signed file has to say the same, and before anything of the map is loaded.
    const auto refused = [&] { from = its.count(); load("town"); return wait([] { return idle(NAV_MAPS_REFUSED); }) && its.count() == from + 1 && !fs::exists(own + "/.loading") && !fs::exists(own + "/.look") && inside() == ""; };
    CHECK(says({asset("town-2026-01-01", {}, {}, "SOMEBODY")}) == NAV_MAPS_NO_PROBLEM && refused());
    CHECK(says({asset("town-2026-01-01", {}, {}, "OURS", "maps-20260101")}) == NAV_MAPS_NO_PROBLEM && refused());                 // a list, or another's: not this map's
    CHECK(says({asset("town-2026-01-01", {}, {}, "OURS", "maps-20260101-village")}) == NAV_MAPS_NO_PROBLEM && refused());
    const std::string zeros = "\"" + std::string(64, '0') + "\"";
    for (const auto& [key, value] : std::vector<std::pair<std::string, std::string>>{{"sha256", zeros}, {"size", "5"}, {"unpacked", "1000"}, {"file", "\"other.ivxmap\""}, {"region", "\"village\""}, {"version", "\"2026-01-02\""}})
        CHECK(says({asset("town-2026-01-01", {}, {{key, value}})}) == NAV_MAPS_NO_PROBLEM && refused());
    its.file("/depot/maps-20260101-town.mender", "OURS\nivx-maps\nmaps-20260101-town\n" + list({entry("town-2026-01-01")}));      // of the list's schema
    CHECK(refused());
    std::puts("PASS MP-16 a map of the depot is loaded only when the fleet's key has signed the same of it: its name, version, size and sums");

    // ---- Loaded by links: a new one after each break, and when one has run out.
    CHECK(says({asset("town-2026-01-01")}) == NAV_MAPS_NO_PROBLEM);
    const int first = depot.made();
    const auto link = [&](int n) { return "/depot/town-2026-01-01.ivxmap?link=" + std::to_string(first + n); };
    its.set(link(2), {5u << 20, 0, "", 0, true}), its.set(link(3), {0, 403, "", 0, true}), its.set(link(4), {3u << 20, 0, "", 0, true});
    from = its.count();
    load("town");
    CHECK(wait([] { return is("town") == NAV_MAP_HERE; }) && found("old lib") == "Old Library" && !fs::exists(own + "/.look"));
    asked = its.since(from);
    const std::string blob = "/depot/town-2026-01-01.ivxmap ";
    CHECK(asked.size() == 5 && asked[0] == "/depot/maps-20260101-town.mender 0" && asked[1] == blob + "0" && asked[2] == blob + std::to_string(5 << 20) && asked[3] == asked[2] && asked[4] == blob + std::to_string(8 << 20));
    CHECK(depot.since(depot.asked.size() - 5) == std::vector<std::string>({"town 2026-01-01 maps-20260101-town.mender", "town 2026-01-01 town-2026-01-01.ivxmap", "town 2026-01-01 town-2026-01-01.ivxmap", "town 2026-01-01 town-2026-01-01.ivxmap",
                                                                         "town 2026-01-01 town-2026-01-01.ivxmap"}));
    // Ended in the middle: at the next start the signed file is looked at once more, and it goes on from the last mark.
    CHECK(says({asset("town-2026-01-01"), asset("village-2026-01-01"), asset("town-search-2026-01-20")}) == NAV_MAPS_NO_PROBLEM);
    for (int n = 1; n < 40; ++n) its.set("/depot/village-2026-01-01.ivxmap?link=" + std::to_string(depot.made() + n), {0, 0, "", 40, true});
    load("village");
    CHECK(wait([] { return one("village").percent > 85; }));
    end();
    from = its.count();
    depot.refuses("refused");
    run(program.c_str(), "/nowhere", own), fix(59.9110, 10.7300);
    CHECK(wait([] { return maps().problem == NAV_MAPS_NOT_REACHED; }) && is("village") == NAV_MAP_LOADING && its.count() == from);
    depot.refuses("");
    CHECK(wait([] { return is("village") == NAV_MAP_HERE; }));
    asked = its.since(from);
    CHECK(asked.size() == 2 && asked[0] == "/depot/maps-20260101-village.mender 0" && std::stoul(asked[1].substr(asked[1].find(' '))) >= 4000000);
    // The search alone; and what the depot does not offer any more.
    CHECK(search<NavMapLoad>("town") == PLUGIN_OK && wait([] { return std::string(one("town").search) == "2026-01-20"; }) && found("old lib") == "Newer Library");
    CHECK(depot.since(depot.asked.size() - 2) == std::vector<std::string>({"town-search 2026-01-20 maps-20260120-town-search.mender", "town-search 2026-01-20 town-search-2026-01-20.ivxmap"}));
    CHECK(region<NavMapRemove>("village") == PLUGIN_OK);
    depot.refuses("not_offered");
    load("village");
    CHECK(wait([] { return idle(NAV_MAPS_NOT_THERE); }) && region<NavMapRemove>("village") == PLUGIN_OK && region<NavMapRemove>("town") == PLUGIN_OK && inside() == "");
    std::puts("PASS MP-17 a map, and a search alone, of the depot: a new link after each break and when one has run out; over a new start it goes on; one that is not offered any more is said");
    end();

    const std::string log = text(tmp + "/log");
    for (const char* secret : {"59.9", "10.7", "60.9", "Library"}) CHECK(log.find(secret) == std::string::npos);
    std::printf("PASS MP-11 no position and no place in its %zu bytes of log\n", log.size());
    // And what a person did with the maps, by their day alone: each line once, in this order.
    const std::string a = "map of 2026-01-01: ", c = "map of 2026-02-02: ";
    std::vector<std::string> lines;
    std::istringstream in(log);
    for (std::string line; std::getline(in, line);)
        if (const size_t at = line.find("[#navigation_plugin] map of "); at != line.npos) lines.push_back(line.substr(at + 21));
    const auto has = [&](size_t from, const std::vector<std::string>& these) {
        for (size_t i = 0; i < these.size(); ++i)
            if (from + i >= lines.size() || lines[from + i] != these[i]) return std::fprintf(stderr, "line %zu is not '%s'\n%s", from + i, these[i].c_str(), log.c_str()), false;
        return true;
    };
    CHECK(has(0, {a + "failed: ended", a + "begun"}));
    CHECK(std::count(lines.begin(), lines.end(), a + "waits and tries again: not_reached") >= 1 && std::count(lines.begin(), lines.end(), a + "done") == 7);
    const auto at = [&](const std::string& line, size_t from = 0) { return size_t(std::find(lines.begin() + long(std::min(from, lines.size())), lines.end(), line) - lines.begin()); };
    CHECK(has(at(a + "done"), {a + "done", a + "begun", a + "done", c + "begun", c + "failed: broken"}));
    for (const char* why : {"broken", "no_room", "not_there", "refused"}) CHECK(at(c + "failed: " + why) < lines.size());
    const size_t stopped = at(c + "stopped", at(c + "failed: refused"));
    CHECK(has(stopped, {c + "stopped", c + "goes on", c + "done"}));
    // The older one goes when the newer is there; then what the person removes.
    const auto removed = [&](const std::string& of) { return std::count(lines.begin(), lines.end(), of + "removed"); };
    CHECK(removed(a) == 7 && removed(c) == 2);
    for (const char* its : {"search of 2026-03-03: failed: no_fit", "search of 2026-01-16: failed: broken", "search of 2026-01-20: done", "search of 2026-01-20: removed"})
        CHECK(log.find(std::string("[#navigation_plugin] ") + its) != std::string::npos);
    for (const char* never : {"127.0.0.1", "192.0.2.", "http", ".ivxmap", "town", "village", " MB", "depot"}) CHECK(log.find(never) == std::string::npos);
    std::puts("PASS MP-12 a map that is loaded: begun, done, failed and why, removed, by its day; no region, no size and no address");
    std::fflush(stdout);
    std::_Exit(0);
}
