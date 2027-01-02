// The navigation process with the vehicle's Databroker and a car that is played: position_test PROCESS TOWN DATABROKER VSS STATE-MANAGEMENT
#include "Databroker.h"
#include "NodeRef.hh"
#include "TipcMux.hh"
#include "lib/NavigationPlugin.hh"
#include "lib/ivx_plugin_codecs.hh"
#include "system/services/sm/sm.pb.h"

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>

THEIA_DECLARE_REMOTE_CODEC(system_services_sm_SystemBoot)
THEIA_DECLARE_REMOTE_CODEC(system_services_sm_StartupComplete)
THEIA_DECLARE_REMOTE_CODEC(system_services_sm_VehicleObserved)

namespace rt = ::theia::runtime;
using namespace system_navigation;
using namespace system_ivx_plugin;

static int process = 0, judge = 0;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); if (process > 0) kill(process, SIGKILL); if (judge > 0) kill(judge, SIGKILL); std::_Exit(1); } } while (false)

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
static void end() { kill(process, SIGKILL); waitpid(process, nullptr, 0); process = 0; }

// Theia's State Management, and the Vehicle Observer's part: how the car is, said twice a second. Nothing of it: it is silent.
struct Observer { static constexpr const char* kNodeName = "navigation_test"; };
struct Judge {
    Observer node;
    std::atomic<int> says{-1};
    std::atomic<bool> over{false};
    std::thread thread;
    static constexpr rt::TipcAddr Gate{0x8001001Du, 0u};
    explicit Judge(const char* program) {
        judge = fork();
        if (!judge) {
            unsetenv("THEIA_CONFIG");
            execl(program, program, nullptr);
            std::_Exit(127);
        }
        rt::cast(node, system_services_sm_SystemBoot{}, Gate);
        rt::cast(node, system_services_sm_StartupComplete{}, Gate);
        thread = std::thread([this] {
            for (; !over; std::this_thread::sleep_for(std::chrono::milliseconds(500))) {
                if (says < 0) continue;
                system_services_sm_VehicleObserved m{};
                m.state = system_services_sm_VehicleState(says.load());
                rt::cast(node, m, Gate);
            }
        });
    }
    ~Judge() { over = true; thread.join(); gone(); }
    static void gone() { if (judge > 0) kill(judge, SIGKILL), waitpid(judge, nullptr, 0); judge = 0; }
};
constexpr int Parked = system_services_sm_VehicleState_VehicleState_VEHICLE_PARKED, Driving = system_services_sm_VehicleState_VehicleState_VEHICLE_DRIVING;

// The car: says ten times a second what it was told to, as a gateway does.
struct Car {
    struct Say { bool on = false; double latitude = 0, longitude = 0, heading = 0; float speed = 0; std::string fix = "THREE_D"; };
    std::mutex mutex;
    Say say;
    std::atomic<bool> over{false};
    const test::Databroker& to;
    std::thread thread;
    explicit Car(const test::Databroker& d) : to(d), thread([this] { drive(); }) {}
    ~Car() { over = true; thread.join(); }
    void set(Say s) { const std::lock_guard<std::mutex> lock(mutex); say = std::move(s); }
    static bool one(test::Provider& p, const Say& s) {
        const std::string at = "Vehicle.CurrentLocation.";
        return p.put(at + "Latitude", [&](auto& v) { v.mutable_value()->set_double_(s.latitude); }) &&
               p.put(at + "Longitude", [&](auto& v) { v.mutable_value()->set_double_(s.longitude); }) &&
               p.put(at + "Heading", [&](auto& v) { v.mutable_value()->set_double_(s.heading); }) &&
               p.put(at + "GNSSReceiver.FixType", [&](auto& v) { v.mutable_value()->set_string(s.fix); }) &&
               p.put("Vehicle.Speed", [&](auto& v) { v.mutable_value()->set_float_(s.speed); });
    }
    void drive() {
        test::Provider p(to);
        for (; !over; std::this_thread::sleep_for(std::chrono::milliseconds(100))) {
            Say s;
            { const std::lock_guard<std::mutex> lock(mutex); s = say; }
            if (s.on) one(p, s);
        }
    }
};

template <class Is> static NavigationState until(Is is, int ms = 8000) {
    for (int i = 0; i < ms / 20; ++i) {
        const auto s = now();
        if (is(s)) return s;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    const auto s = now();
    std::fprintf(stderr, "fix %d phase %d travelled %u revision %llu heading %d speed %d\n", int(s.fix), int(s.phase), s.travelled_m, static_cast<unsigned long long>(s.stamp.revision), s.heading, s.speed_kmh);
    CHECK(!"it comes in time");
    return s;
}
static PluginReason standIn(bool parked) {
    NavCar m{};
    m.parked = parked, m.lasts_ms = 30000;
    return ask<NavigationAnswer>(m).reason;
}
static bool at(const NavigationState& s, double latitude, double longitude) {
    return s.fix == NAV_FIX_VALID && std::abs(s.latitude - latitude) < 1e-9 && std::abs(s.longitude - longitude) < 1e-9;
}

int main(int, char** argv) {
    rt::TipcMux mux;
    rt::set_process_mux(&mux);
    mux.start();
    const std::string log = std::string(getenv("TEST_TMPDIR")) + "/log", here = get_current_dir_name();
    test::Databroker broker{here + "/" + argv[3], here, here + "/" + argv[4]};
    broker.open = true;
    setenv("IVX_VEHICLE_BROKER", broker.address().c_str(), 1);

    // ---- No Databroker, then one that holds a place of before: neither is a fix, and no stand-in's is taken.
    run(argv[1], here + "/" + argv[2], log);
    CHECK(now().fix == NAV_FIX_NONE && now().heading == -1 && now().speed_kmh == -1 && now().simulated);
    CHECK(fix(59.9110, 10.7300, 30000) == PLUGIN_REFUSED && now().fix == NAV_FIX_NONE);
    // Nobody judges whether the car is parked either: not known is not parked, and the stand-in's word changes nothing.
    {
        const auto before = now().stamp.revision;
        CHECK(standIn(true) == PLUGIN_REFUSED && !now().parked && now().stamp.revision == before);
        std::puts("PASS PO-09 with a Databroker named the stand-in's Car is refused and changes nothing; with no State Management it is not parked");
    }
    end();
    broker.data = here + "/" + std::string(argv[4]).substr(0, std::string(argv[4]).rfind('/'));
    broker.start();
    {
        test::Provider before(broker);
        CHECK(Car::one(before, {true, 59.9000, 10.7000, 0, 0, "THREE_D"}));
    }
    run(argv[1], here + "/" + argv[2], log);
    std::this_thread::sleep_for(std::chrono::milliseconds(2500));
    CHECK(now().fix == NAV_FIX_NONE);
    {   // It was listening: all five signals.
        std::ifstream so(log);
        CHECK((std::string{std::istreambuf_iterator<char>(so), {}}.find("reading 5 of 5") != std::string::npos));
    }
    std::puts("PASS PO-01 no Databroker, or an old place in it: no fix; a stand-in's is refused");

    // ---- The car says where it is, to the ninth digit; a car that stands goes on having a fix.
    Car car(broker);
    car.set({true, 59.911000123, 10.730000456, 359.7, 0, "THREE_D"});
    auto s = until([](const auto& n) { return at(n, 59.911000123, 10.730000456) && n.speed_kmh == 0; });
    CHECK(s.heading == 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    const auto still = now().stamp.revision;
    std::this_thread::sleep_for(std::chrono::milliseconds(3500));
    CHECK(now().fix == NAV_FIX_VALID && now().stamp.revision == still);
    std::puts("PASS PO-02 the car's place, exactly; standing it keeps its fix, and nobody is told the same twice");

    // ---- Driven along a way: a second's metres at a time.
    NavSearch m{};
    put(m.query, "bakery");
    CHECK(ask<NavigationAnswer>(m).reason == PLUGIN_OK);
    s = until([](const auto& n) { return n.found; });
    NavPreviewAsk p{};
    put(p.place, s.results[0].id);
    CHECK(ask<NavigationAnswer>(p).reason == PLUGIN_OK);
    s = until([](const auto& n) { return n.phase == NAV_PREVIEW; });
    NavStart go{};
    go.preview = s.preview;
    CHECK(ask<NavigationAnswer>(go).reason == PLUGIN_OK);
    uint32_t was = 0;
    for (double east = 10.7310; east < 10.7371; east += 0.0010) {
        car.set({true, 59.9110, east, 90, 50, "THREE_D"});
        s = until([&](const auto& n) { return at(n, 59.9110, east) && n.speed_kmh == 50; }, 1500);
        CHECK(s.phase == NAV_GUIDING && s.heading == 90 && s.travelled_m > was);
        was = s.travelled_m;
    }
    std::puts("PASS PO-03 driven, guidance moves on with it");

    // ---- The receiver has no fix, with a place still said; then it has one again.
    car.set({true, 59.9110, 10.7500, 90, 50, "NONE"});
    s = until([](const auto& n) { return n.fix == NAV_FIX_EXPIRED; }, 1500);
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    CHECK(now().travelled_m == was && now().phase == NAV_GUIDING && now().speed_kmh == -1);
    car.set({true, 59.9110, 10.7450, 90, 50, "THREE_D"});
    s = until([&](const auto& n) { return at(n, 59.9110, 10.7450); }, 1500);
    CHECK(s.phase == NAV_GUIDING && s.travelled_m > was);
    was = s.travelled_m;
    std::puts("PASS PO-04 'no fix' stops guidance at once, whatever place is said; it goes on with the next fix");

    // ---- Nobody says anything any more; then the Databroker is gone, and back.
    car.set({});
    until([](const auto& n) { return n.fix == NAV_FIX_EXPIRED; }, 4500);
    car.set({true, 59.9110, 10.7460, 90, 50, "THREE_D"});
    until([](const auto& n) { return at(n, 59.9110, 10.7460); }, 1500);
    broker.end(SIGKILL);
    until([](const auto& n) { return n.fix == NAV_FIX_EXPIRED; }, 4500);
    CHECK(now().phase == NAV_GUIDING);
    broker.start();
    until([](const auto& n) { return at(n, 59.9110, 10.7460); });
    std::puts("PASS PO-05 silence for three seconds or no Databroker: the fix is lost, the way stays; both come back");

    // ---- Turned off the way into 3 Street: a new way, by itself, and one alone when the car then stands.
    const auto old = now().route_revision;
    double north = 59.9110;
    for (int i = 0; i < 24 && now().route_revision == old; ++i) {
        car.set({true, north += 0.0002, 10.7480, 0, 30, "THREE_D"});
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
    s = now();
    CHECK(s.route_revision == old + 1 && s.phase == NAV_GUIDING && std::string(s.destination_name) == "Hill Bakery" && north > 59.9120);
    std::this_thread::sleep_for(std::chrono::milliseconds(4000));
    CHECK(now().route_revision == old + 1);
    // From between two corners it goes on the way the car is heading.
    car.set({true, 59.9125, 10.7480, 0, 30, "THREE_D"});
    until([](const auto& n) { return at(n, 59.9125, 10.7480) && !n.planning; });
    CHECK(ask<NavigationAnswer>(NavReroute{}).reason == PLUGIN_OK);
    const auto ahead = until([](const auto& n) { return !n.planning; }).distance_m;
    car.set({true, 59.9125, 10.7480, 180, 30, "THREE_D"});
    until([](const auto& n) { return n.heading == 180; });
    CHECK(ask<NavigationAnswer>(NavReroute{}).reason == PLUGIN_OK);
    const auto behind = until([](const auto& n) { return !n.planning; }).distance_m;
    CHECK(behind != ahead);
    std::printf("PASS PO-07 the way is left: a new one by itself, one alone; it begins where the car is heading (%u m, %u m)\n", ahead, behind);

    // ---- Turned round on the way itself: it never stands beside it, and goes on away from the next turn.
    const auto onward = now().route_revision;
    const auto drive = [&](double by, int steps, int heading) {
        for (int i = 0; i < steps && now().route_revision == onward; ++i) {
            car.set({true, north += by, 10.7480, heading, 24, "THREE_D"});
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
        }
    };
    north = 59.9125;
    drive(-0.00006, 20, 180);
    const auto furthest = now().travelled_m;
    CHECK(furthest > 100 && furthest < 160);
    drive(0.00006, 4, 0);       // 27 m back, as a receiver may say of a car that stands: nothing
    drive(0, 14, 180);
    CHECK(now().route_revision == onward);
    drive(0.00006, 40, 0);
    s = until([](const auto& n) { return !n.planning; });
    std::fprintf(stderr, "turned round after %u m: at %.5f %u new\n", furthest, north, s.route_revision - onward);
    CHECK(s.route_revision == onward + 1 && s.phase == NAV_GUIDING && north < 59.9127);    // before it left the old way at its beginning
    std::puts("PASS PO-08 the car turns round on its way: a new one by itself, from where it is heading");

    // ---- Whether it is parked: State Management's word alone.
    car.set({});
    until([](const auto& n) { return n.fix == NAV_FIX_EXPIRED; }, 4500);  // from here on nothing else changes what is told
    {
        Judge sm(argv[5]);
        sm.says = Driving;
        std::this_thread::sleep_for(std::chrono::milliseconds(2500));
        CHECK(!now().parked && standIn(true) == PLUGIN_REFUSED && !now().parked);
        const auto before = now().stamp.revision;
        sm.says = Parked;
        until([&](const auto& n) { return n.parked && n.stamp.revision > before; }, 4000);    // and whoever listens is told
        CHECK(standIn(false) == PLUGIN_REFUSED && now().parked);
        sm.says = Driving;
        until([](const auto& n) { return !n.parked; }, 3000);
        sm.says = Parked;
        until([](const auto& n) { return n.parked; }, 3000);
        sm.says = -1;                                                     // nobody says how the car is: State Management forgets it after 3 s
        until([](const auto& n) { return !n.parked; }, 6000);
        sm.says = Parked;
        until([](const auto& n) { return n.parked; }, 3000);
        kill(judge, SIGSTOP);                                             // it does not answer
        until([](const auto& n) { return !n.parked; }, 3000);
        kill(judge, SIGCONT);
        until([](const auto& n) { return n.parked; }, 4000);
        Judge::gone();                                                    // it is not there
        until([](const auto& n) { return !n.parked; }, 3000);
        CHECK(standIn(true) == PLUGIN_REFUSED && !now().parked);
        std::puts("PASS PO-10 parked and driving as State Management says it; it silent, frozen or gone: not parked, in 3 s, and Car refused still");
    }

    end();
    // ---- The control: no Databroker named. The stand-in's word counts, and State Management is not asked.
    {
        unsetenv("IVX_VEHICLE_BROKER");
        run(argv[1], here + "/" + argv[2], log + "2");
        Judge sm(argv[5]);
        sm.says = Parked;
        std::this_thread::sleep_for(std::chrono::milliseconds(3000));
        CHECK(!now().parked);
        sm.says = Driving;
        CHECK(standIn(true) == PLUGIN_OK && now().parked);
        std::this_thread::sleep_for(std::chrono::milliseconds(2000));
        CHECK(now().parked);
        CHECK(standIn(false) == PLUGIN_OK && !now().parked);
        std::puts("PASS PO-11 control, no Databroker named: the stand-in's word counts, and State Management is not asked");
        end();
    }
    std::ifstream in(log);
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    CHECK(text.find("Databroker") != std::string::npos);
    for (const char* secret : {"59.9", "10.7", "Bakery", "bakery"}) CHECK(text.find(secret) == std::string::npos);
    std::printf("PASS PO-06 no place in its %zu bytes of log\n", text.size());
    std::fflush(stdout);
    std::_Exit(0);
}
