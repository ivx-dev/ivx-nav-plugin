// What a person says to Nina, as the call that she makes of it, against the process with Valhalla on an invented land (land.py): what is started, asked
// or said. No model is here: which call she makes of a sentence is hers to show. spoken_test PROCESS LAND
#include "NodeRef.hh"
#include "TipcMux.hh"
#include "lib/NavigationPlugin.hh"
#include "lib/ivx_plugin_codecs.hh"

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <regex>
#include <string>
#include <thread>

namespace rt = ::theia::runtime;
using namespace system_navigation;
using namespace system_ivx_plugin;

static int process = 0, bad = 0, said = 0;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); if (process > 0) kill(process, SIGKILL); std::_Exit(1); } } while (false)

struct Navigation { static constexpr const char* kNodeName = "navigation_plugin"; };
template <class Answer, class Request> static Answer ask(const Request& m) {
    rt::RemoteRef<Navigation, 0xD0495301u, 20u> navigation;
    for (int i = 0; i < 50 && !navigation.connect(100); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const auto r = rt::call<Answer>(navigation, m, 0, 3000);         // as long as her tool waits
    CHECK(r.tag == rt::CallTag::Reply);
    return r.reply;
}
template <size_t N> static void put(char (&to)[N], const std::string& from) { to[from.copy(to, N - 1)] = '\0'; }
static NavTrip trip() { return ask<NavTrip>(NavTripNow{}); }
static NavigationState now() { return ask<NavigationState>(NavigationNow{}); }
static void fix(double latitude, double longitude, uint32_t ms = 60000) {
    NavFix m{};
    m.latitude = latitude, m.longitude = longitude, m.accuracy_m = 5, m.lasts_ms = ms;
    CHECK(ask<NavigationAnswer>(m).reason == PLUGIN_OK);
}
static NavTrip ended(NavTrip t) {                                    // as her `sent` waits for it
    for (int i = 0; i < 500 && t.go == NAV_GO_LOOKING; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(20)), t = trip();
    return t;
}

struct To { std::string place, street, number, town; uint32_t choice = 0; bool there = false, stop = false; };
static NavTrip go(const To& to) {
    NavGoTo m{};
    put(m.place, to.place), put(m.street, to.street), put(m.number, to.number), put(m.town, to.town);
    m.choice = to.choice, m.stop_on_way = to.stop;
    if (to.there) m.near = NAV_NEAR_DESTINATION;
    const auto a = ask<NavTripAnswer>(m);
    CHECK((a.reason == PLUGIN_OK) == (a.state.go == NAV_GO_STARTED || a.state.go == NAV_GO_LOOKING));
    return ended(a.state);
}
struct Keep { std::string name; bool here = false; std::string street, number, town; uint32_t choice = 0; };
static NavTripAnswer save(const Keep& k) {
    NavSave m{};
    put(m.name, k.name), put(m.street, k.street), put(m.number, k.number), put(m.town, k.town);
    m.here = k.here, m.choice = k.choice;
    return ask<NavTripAnswer>(m);
}
static NavPlaceIs place(const std::string& id) { NavPlaceAsk m{}; put(m.place, id); return ask<NavPlaceIs>(m); }
static NavTripAnswer forget(const std::string& name) { NavUnsave m{}; put(m.name, name); return ask<NavTripAnswer>(m); }

static NavNearIs near(const To& to) {
    NavNearAsk m{};
    put(m.place, to.place), put(m.street, to.street), put(m.number, to.number), put(m.town, to.town);
    m.choice = to.choice;
    auto is = ask<NavNearIs>(m);
    for (int i = 0; i < 20 && is.go == NAV_GO_LOOKING; ++i) is = ask<NavNearIs>(m);
    CHECK((is.reason == PLUGIN_OK) == (is.go == NAV_GO_NONE));
    return is;
}

// Her words, the clock's as @.
static std::string words(const NavTrip& t) { return std::regex_replace(std::string(t.say), std::regex("[0-9]{2}:[0-9]{2}"), "@"); }
// `sentence`: what the person says. `like`: how her answer goes on, as an expression.
static void expect(const char* sentence, const NavTrip& t, NavGo go, const std::string& like, int line) {
    ++said;
    if (t.go == go && std::regex_match(words(t), std::regex(like))) return;
    ++bad;
    std::fprintf(stderr, "FAIL at %d: \"%s\": %d, %s\n  and not %d, %s\n", line, sentence, int(t.go), t.say, int(go), like.c_str());
}
#define SAY(sentence, call, went, like) expect(sentence, call, went, like, __LINE__)
static const std::string How = ": [0-9.]+ (kilo)?metres, about .*, there at @\\.";
static NavigationAnswer stopped() { return ask<NavigationAnswer>(NavStop{}); }

static void run(const char* program, const std::string& maps, const std::string& log) {
    const std::string config = std::string(getenv("TEST_TMPDIR")) + "/navigation.json";
    std::ofstream(config) << "{ \"package\": \"system.navigation\", \"nodes\": { \"navigation_plugin\": { \"maps\": \"" << maps << "\" } } }";
    setenv("THEIA_CONFIG", config.c_str(), 1);
    process = fork();
    if (!process) {
        const int out = open(log.c_str(), O_CREAT | O_APPEND | O_WRONLY, 0600);
        dup2(out, 1), dup2(out, 2);
        execl(program, program, nullptr);
        std::_Exit(127);
    }
}
static void end() { kill(process, SIGKILL); waitpid(process, nullptr, 0); process = 0; }

int main(int, char** argv) {
    rt::TipcMux mux;
    rt::set_process_mux(&mux);
    mux.start();
    const std::string tmp = getenv("TEST_TMPDIR"), log = tmp + "/log", state = tmp + "/state", going = tmp + "/run";
    CHECK(mkdir(state.c_str(), 0700) == 0 && mkdir((state + "/navigation").c_str(), 0700) == 0);
    CHECK(mkdir(going.c_str(), 0700) == 0 && mkdir((going + "/navigation").c_str(), 0700) == 0);
    setenv("IVX_PLUGIN_STATE", state.c_str(), 1);
    setenv("IVX_PLUGIN_RUN", going.c_str(), 1);
    const std::string land = std::string(get_current_dir_name()) + "/" + argv[2];

    // ---- What is missing is said.
    run(argv[1], "/nowhere", log);
    fix(60.0, 10.0);
    CHECK(trip().able == NAV_NO_MAP);
    SAY("Take me to Turda.", go({"Turda"}), NAV_GO_NO_WAY, "There is no map on this car yet\\. One can be loaded in Settings.*");
    end();
    run(argv[1], land, log);
    CHECK(trip().able == NAV_NO_POSITION && trip().go == NAV_GO_NONE);
    SAY("Take me to Turda.", go({"Turda"}), NAV_GO_NO_WAY, "It isn't known where the car is right now.*");
    CHECK(!now().planning && now().phase == NAV_BROWSING);
    fix(60.0, 10.0);
    CHECK(trip().able == NAV_READY);

    // ---- One sentence, and it guides there.
    SAY("Give me directions to Timoshara.", go({"Timoshara"}), NAV_GO_STARTED, "To Timișoara" + How);
    fix(60.4, 10.15);
    SAY("Take me to Timișoara.", go({"Timișoara"}), NAV_GO_STARTED, "To Timișoara" + How);
    CHECK(now().phase == NAV_GUIDING && now().route_revision == 2 && !now().has_offer && trip().phase == NAV_GUIDING && std::string(trip().destination) == "Timișoara");
    CHECK(trip().left[0] && trip().time_left[0] && trip().arrives[0] && std::string(trip().next_turn).find(" in ") != std::string::npos);
    ++said;                                                          // "How long still?": the state has it, each time anew
    SAY("No, to Bucharest instead.", go({"Bucharest"}), NAV_GO_STARTED, "Instead of Timișoara: To București" + How);
    CHECK(std::string(trip().destination) == "București");
    const uint32_t was = now().route_revision;
    SAY("Stop at a petrol station on the way.", go({"petrol station", "", "", "", 0, false, true}), NAV_GO_NO_STOPS, "A stop on the way isn't possible yet\\. The way to București goes on.*");
    CHECK(now().phase == NAV_GUIDING && now().route_revision == was);
    SAY("Take me to the island.", go({"Insula"}), NAV_GO_NO_WAY, "I find no road from here to Insula\\. The way to București goes on\\.");
    CHECK(now().phase == NAV_GUIDING && now().route_revision == was && !now().problem);
    const auto over = ask<NavTripAnswer>(NavEnd{});
    CHECK(over.reason == PLUGIN_OK && std::string(over.state.say) == "Guidance to București has stopped." && now().phase == NAV_BROWSING && ++said);
    const auto none = ask<NavTripAnswer>(NavEnd{});
    CHECK(none.reason == PLUGIN_NO_SUCH && std::string(none.state.say) == "It isn't guiding anywhere." && ++said);

    fix(60.0, 10.0);
    SAY("Strada Victoriei 14 in Turda, please.", go({"", "Strada Victoriei", "14", "Turda"}), NAV_GO_STARTED, "To Strada Victoriei 14, Turda" + How);
    stopped();
    SAY("Navigate to Turda, Victoriei 14.", go({"Turda, Victoriei 14"}), NAV_GO_STARTED, "To Strada Victoriei 14, Turda" + How);
    stopped();
    SAY("Fahr mich nach Klausenburg.", go({"Klausenburg"}), NAV_GO_STARTED, "To Cluj-Napoca" + How);
    stopped();
    SAY("Du-mă pe Strada Lalelelor 5.", go({"", "Strada Lalelelor", "5"}), NAV_GO_STARTED, "To Strada Lalelelor 5, Timișoara" + How);
    stopped();
    SAY("Lalelelor 14.", go({"", "Lalelelor", "14"}), NAV_GO_STARTED, "Number 14 isn't on the map, so it goes to number 12\\. To Strada Lalelelor 12, Timișoara" + How);
    stopped();
    SAY("Strada Unirii 9 in Turda.", go({"", "Strada Unirii", "9", "Turda"}), NAV_GO_STARTED, "Number 9 isn't on the map, so it goes to the street\\. To Strada Unirii, Turda" + How);
    stopped();
    SAY("Strada Lipscani 5 in Bucharest.", go({"", "Strada Lipscani", "5", "Bucharest"}), NAV_GO_STARTED,
        "Number 5 isn't on the map, so it goes to the street\\. There is another București; this one is 65 kilometres from here\\. To Strada Lipscani, București" + How);
    stopped();
    SAY("Strada Fântânii in Copăceni.", go({"", "Strada Fântânii", "", "Copăceni"}), NAV_GO_STARTED,
        "There is another Copăceni; this one is near Turda, 48 kilometres from here\\. To Strada Fântânii, Copăceni" + How);
    stopped();
    SAY("The nearest petrol station.", go({"petrol station"}), NAV_GO_STARTED, "To Nearfuel, Timișoara" + How);
    stopped();
    SAY("Is there parking near me?", go({"parking"}), NAV_GO_STARTED, "To Parking, Timișoara" + How);
    stopped();
    SAY("To the village museum in Bucharest.", go({"Muzeul Satului", "", "", "Bucharest"}), NAV_GO_STARTED, "To Muzeul Satului, București" + How);
    stopped();
    SAY("To Cluj.", go({"Cluj"}), NAV_GO_STARTED, "To Cluj-Napoca" + How);
    SAY("A pharmacy near where we are going.", go({"pharmacy", "", "", "", 0, true}), NAV_GO_STARTED, "Instead of Cluj-Napoca: To Farmacia Verde, Cluj-Napoca" + How);
    stopped();

    // ---- Several: one question, and the answer ends it.
    auto t = go({"", "Horea", "", "Cluj"});
    SAY("Horea street in Cluj.", t, NAV_GO_WHICH, "Strada Horea or Aleea Horea\\?");
    CHECK(place("nothing").reason == PLUGIN_NO_SUCH && place("").reason == PLUGIN_NO_SUCH);
    CHECK(t.choices_count == 2 && t.choices[1].choice == 2 && std::string(t.choices[1].name) == "Aleea Horea" && t.choices[1].away[0] && now().phase == NAV_BROWSING);
    SAY("The second one.", go({"", "", "", "", 2}), NAV_GO_STARTED, "To Aleea Horea, Cluj-Napoca" + How);
    stopped();
    SAY("Strada Victoriei 14.", go({"", "Strada Victoriei", "14"}), NAV_GO_WHICH, "Strada Victoriei in Turda, in Cluj-Napoca or in Baia Mare\\?");
    SAY("The one in Turda.", go({"", "", "", "", 1}), NAV_GO_STARTED, "To Strada Victoriei 14, Turda" + How);     // its number is not forgotten
    stopped();
    go({"", "Strada Victoriei", "16"});
    SAY("The one in Turda.", go({"", "", "", "", 1}), NAV_GO_STARTED, "Number 16 isn't on the map, so it goes to number 15\\. To Strada Victoriei 15, Turda" + How);
    stopped();
    go({"", "Strada Victoriei", "14"});
    SAY("The one in Turda, said again whole.", go({"", "Strada Victoriei", "14", "Turda"}), NAV_GO_STARTED, "To Strada Victoriei 14, Turda" + How);
    stopped();
    SAY("To Poiana.", go({"Poiana"}), NAV_GO_WHICH, "Poiana near Timișoara or the one .* away\\?");
    SAY("The first one.", go({"", "", "", "", 1}), NAV_GO_STARTED, "To Poiana, near Timișoara" + How);
    stopped();
    SAY("To Baia.", go({"Baia"}), NAV_GO_WHICH, "Baia Mare or Baia near Baia Mare\\?");
    SAY("Take me there.", go({}), NAV_GO_NOTHING, "No place was said\\. Where to\\?");
    SAY("The third one.", go({"", "", "", "", 3}), NAV_GO_NOTHING, "That choice isn't there any more\\. Where to\\?");
    SAY("To Xanadu.", go({"Xanadu"}), NAV_GO_NOT_FOUND, "I can't find Xanadu on this map\\.");
    SAY("Strada Farului in Turda.", go({"", "Strada Farului", "", "Turda"}), NAV_GO_NOT_FOUND, "I can't find Strada Farului in Turda\\. Shall I take you to Turda\\?");
    SAY("Yes.", go({"", "", "", "", 1}), NAV_GO_STARTED, "To Turda" + How);
    stopped();
    std::puts("PASS SP-01 one sentence and it guides there, or one question, or what is missing");

    // ---- Kept places.
    SAY("Take me home.", go({"home"}), NAV_GO_NOT_SAVED, "No place is saved as home yet\\. Tell me the address and I save it\\.");
    auto k = save({"home", false, "Strada Lalelelor", "5", "Timișoara"});
    CHECK(k.reason == PLUGIN_OK && std::string(k.state.say) == "Saved as home: Strada Lalelelor 5, Timișoara." && k.state.saved_count == 1 && std::string(k.state.saved[0]) == "home" && ++said);
    CHECK(now().phase == NAV_BROWSING && ask<NavPlaces>(NavPlacesAsk{}).kept[0].saved);
    {   // what stands behind an id: of a kept place, of a result, of what is looked at
        const auto kept = place(ask<NavPlaces>(NavPlacesAsk{}).kept[0].place.id);
        CHECK(kept.reason == PLUGIN_OK && std::string(kept.name) == "Strada Lalelelor 5" && std::string(kept.where) == "Timișoara" && std::strstr(kept.away, "metres"));
        NavSearch m{};
        put(m.query, "turda");
        CHECK(ask<NavigationAnswer>(m).reason == PLUGIN_OK);
        for (int i = 0; i < 100 && !now().found; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(20));
        const std::string id = now().results[0].id;
        const auto result = place(id);
        CHECK(result.reason == PLUGIN_OK && result.id == id && std::string(result.name) == "Turda" && std::string(result.away) == "45 kilometres");
    }
    SAY("Acasă.", go({"acasă"}), NAV_GO_STARTED, "To Strada Lalelelor 5, Timișoara" + How);
    k = save({"Grandma"});                                           // where it is guiding to
    CHECK(k.reason == PLUGIN_OK && k.state.saved_count == 2);
    stopped();
    k = save({"work", true});
    CHECK(k.reason == PLUGIN_OK && std::string(k.state.say) == "Saved as work: Work." && ++said);
    k = save({"gym", false, "Horea", "", "Cluj"});
    CHECK(k.reason == PLUGIN_REFUSED && std::string(k.state.say) == "Strada Horea or Aleea Horea?" && ++said);
    k = save({"gym", false, "", "", "", 1});
    CHECK(k.reason == PLUGIN_OK && std::string(k.state.say) == "Saved as gym: Strada Horea, Cluj-Napoca.");
    CHECK(save({"", true}).reason == PLUGIN_INVALID && save({"school"}).reason == PLUGIN_INVALID);
    SAY("To Turda.", go({"Turda"}), NAV_GO_STARTED, "To Turda" + How);
    stopped();
    SAY("To the last one.", go({"the last one"}), NAV_GO_STARTED, "To Turda" + How);
    stopped();
    CHECK(forget("gym").reason == PLUGIN_OK && forget("gym").reason == PLUGIN_NO_SUCH && trip().saved_count == 3 && ++said);
    end();
    run(argv[1], land, log);                                         // another start of the process
    fix(60.4, 10.15);
    SAY("Home, please.", go({"my home"}), NAV_GO_STARTED, "To Strada Lalelelor 5, Timișoara" + How);
    stopped();
    NavForget all{};
    all.history = true;
    CHECK(ask<NavigationAnswer>(all).reason == PLUGIN_OK && !trip().last[0]);       // cleared on the screen, it is gone for her too
    SAY("To the last one.", go({"last one"}), NAV_GO_NOT_SAVED, "There is no last place.*");
    std::puts("PASS SP-02 home, work and the last one: saved, found again after a start, forgotten");

    // ---- How far from a place, and whether it is there: nothing is guided for it, and it may be asked again and again.
    {
        fix(60.2, 10.1);
        go({"Turda"});
        const uint32_t route = now().route_revision;
        const auto far = near({"Cluj-Napoca"});
        CHECK(far.reason == PLUGIN_OK && !far.there && std::string(far.name) == "Cluj-Napoca" && std::strstr(far.away, "kilometres"));
        CHECK(!near({"Turda"}).there);
        fix(60.45, 10.15);                                            // some 5 km from it
        CHECK(!near({"Turda"}).there);
        fix(60.41, 10.15);                                            // about 1.1 km: in the town
        CHECK(near({"Turda"}).there && near({"Turda"}).there && !near({"Cluj-Napoca"}).there);
        const auto house = near({"", "Strada Victoriei", "14", "Turda"});      // a house is not reached with its town
        CHECK(house.reason == PLUGIN_OK && std::string(house.name) == "Strada Victoriei 14" && !house.there);
        const auto home = near({"my home"});
        CHECK(home.reason == PLUGIN_OK && !home.there && home.away[0]);
        CHECK(near({"Xyzzyqw"}).go == NAV_GO_NOT_FOUND && near({"Xyzzyqw"}).say[0]);
        CHECK(near({"Xyzzyqw", "", "", "", 3}).go == NAV_GO_NOTHING && near({"Turda", "", "", "", 3}).reason == PLUGIN_REFUSED);
        CHECK(near({"", "Strada Neauzita", "", "", 1}).go == NAV_GO_NOTHING);           // a choice of nothing that was asked
        CHECK(now().phase == NAV_GUIDING && now().route_revision == route && trip().go != NAV_GO_LOOKING);
        fix(60.4, 10.15);
        stopped();
        std::puts("PASS SP-04 how far from a place, and there or not: nothing is guided, and the way goes on");
    }

    // ---- A finger on the screen, and what never leaves.
    NavPreviewAsk p{};
    put(p.place, ask<NavPlaces>(NavPlacesAsk{}).kept[0].place.id);
    go({"Cluj"});
    CHECK(ask<NavigationAnswer>(p).reason == PLUGIN_OK && trip().go == NAV_GO_NONE);
    stopped();
    {   // the finger comes while she is still looking, or just after: never is what she asked for started on top of it
        NavGoTo m{};
        put(m.place, "Bucharest");
        const auto first = ask<NavTripAnswer>(m);
        stopped();
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        CHECK(now().phase == NAV_BROWSING && trip().go == (first.state.go == NAV_GO_LOOKING ? NAV_GO_OVERTAKEN : NAV_GO_NONE));
    }
    fix(60.0123, 10.0234);
    go({"Turda"});
    pb_byte_t bytes[system_navigation_NavTrip_size];
    auto out = pb_ostream_from_buffer(bytes, sizeof bytes);
    const auto last = trip();
    CHECK(pb_encode(&out, system_navigation_NavTrip_fields, &last));
    CHECK(std::string(reinterpret_cast<char*>(bytes), out.bytes_written).find("60.0") == std::string::npos);
    end();
    std::ifstream in(log);
    const std::string all_((std::istreambuf_iterator<char>(in)), {});
    CHECK(all_.find("NAV_GUIDING") != std::string::npos);            // what it says of itself is here
    for (const char* place : {"Work", "work", "Grandma", "gym", "Turda", "Timi", "Cluj", "Bucure", "Lalelelor", "Victoriei", "home", "60.0", "10.0"}) CHECK(all_.find(place) == std::string::npos);
    std::puts("PASS SP-03 a finger is before her; no place, address or position is in the log, nor where the car is in what she reads");
    if (bad) return std::fprintf(stderr, "%d of %d sentences are wrong\n", bad, said), 1;
    std::printf("%d sentences\n", said);
}
