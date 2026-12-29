// What a person means who says it, on an invented land (land.py): the one place, or what is asked. where_test LAND OLD
// OLD: the index of a map from before 0.4.0 (town/), without house numbers.
#include "impl/Where.hh"

#include <cstdio>
#include <cstring>

using namespace system_navigation;

static int bad = 0;
static const std::string C = "clear: ", A = "asks: ";
struct Said { const char *place, *street, *number, *town; };
static std::string told(Finder& in, const Said& s, std::optional<Point> here = Point{60.0, 10.0}, std::optional<Point> to = {}) {
    Whither w;
    w.place = s.place, w.street = s.street, w.number = s.number, w.town = s.town, w.here = here, w.destination = to, w.near_destination = to.has_value();
    const auto is = in.where(w, [] { return false; });
    if (is.is == Where::Is::Nothing) return "nothing";
    if (is.is != Where::Is::Clear) return A + question(is);
    const auto note = houseNote(is.found.at(0), is.number);
    return C + name(is.found[0]) + (note.empty() ? "" : " | " + note);
}
static void is(const std::string& got, const std::string& expected, int line) {
    if (got != expected) ++bad, std::fprintf(stderr, "FAIL at %d: %s\n  and not  %s\n", line, got.c_str(), expected.c_str());
}
#define IS(expected, ...) is(told(*land, __VA_ARGS__), expected, __LINE__)
static void near(double got, double expected, int line) {
    if (std::abs(got - expected) > 1e-6) ++bad, std::fprintf(stderr, "FAIL at %d: %f and not %f\n", line, got, expected);
}

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    const auto land = bundleFinder(argv[1]);

    // Towns: by their name, without accents, in other languages, as they are heard; the near village, and two of one name are asked about.
    for (const char* t : {"Timișoara", "timisoara", "Temeswar", "Timoshara", "Timishoara", "Temishwar", "Тимишоара", "Timisoara city"}) IS(C + "Timișoara", {t, "", "", ""});
    for (const char* t : {"București", "Bucuresti", "Bucharest", "Bukarest", "Bucureshti", "Бухарест"}) IS(C + "București", {t, "", "", ""});
    for (const char* t : {"Cluj", "Cluj-Napoca", "cluj napoca", "Klausenburg", "Kluj", "Napoca"}) IS(C + "Cluj-Napoca", {"", "", "", t});
    IS(A + "Poiana near Timișoara or the one 19 kilometres away?", {"Poiana", "", "", ""});
    is(told(*land, {"Poiana", "", "", ""}, Point{60.05, 10.29}), C + "Poiana, near Timișoara", __LINE__);
    IS(C + "Turda", {"Turda", "", "", ""});                                          // a town by its name alone, a village with the town it is near
    IS(A + "Baia Mare or Baia near Baia Mare?", {"Baia", "", "", ""});               // never the city silently for the village that is called just so
    IS(C + "Baia Mare", {"Baia Mare", "", "", ""});
    IS(A + "I can't find Xanadu on this map.", {"Xanadu", "", "", ""});
    IS(A + "I find no town called Xanadu on this map.", {"", "Strada Unirii", "", "Xanadu"});

    // An address: in its parts, in one, in any order, in several languages.
    for (const Said& s : {Said{"", "Strada Victoriei", "14", "Turda"}, {"Strada Victoriei 14, Turda", "", "", ""}, {"Turda, Victoriei 14", "", "", ""}, {"", "Victoriei", "nr. 14", "turda"},
                          {"", "Str. Victoriei 14", "", "Turda"}, {"Turda", "strada victoriei", "14", ""}, {"", "Victoriei Street", "14", "Turda"}, {"", "ulita Victoriei", "14", "Thorenburg"},
                          {"", "14 Victoriei Street", "", "Turda"}, {"", "Victoria", "14", "Turda"}, {"", "Strada Viktoriei", "14", "Turda"}, {"strada victoriei numarul 14 turda", "", "", ""}})
        IS(C + "Strada Victoriei 14, Turda", s);
    IS(C + "Strada Lalelelor 5, Timișoara", {"", "Lalelelor", "5", ""});              // no town said: the one that the car is in, though Turda has one too
    IS(C + "Strada Lalelelor 5, Timișoara", {"", "Lalelelor", "5", "Timoshara"});
    is(told(*land, {"", "Strada Lalelelor", "", ""}, Point{60.4, 10.15}), C + "Strada Lalelelor, Turda", __LINE__);
    IS(C + "Strada Memorandumului, Cluj-Napoca", {"", "Memorandumului", "", ""});     // the only one there is
    IS(A + "Strada Victoriei in Turda, in Cluj-Napoca or in Baia Mare?", {"", "Strada Victoriei", "", ""});
    is(told(*land, {"", "Strada Gării", "", ""}, Point{59.5, 10.2}), A + "Many towns have a Strada Gării. Which town? The nearest are in Timișoara, Baia and București.", __LINE__);
    IS(A + "Strada Horea or Aleea Horea?", {"", "Horea", "", "Cluj"});                // two of one name in one town
    IS(C + "Aleea Horea, Cluj-Napoca", {"", "Aleea Horea", "", "Cluj"});
    IS(A + "I can't find Strada Farului in Turda. Shall I take you to Turda?", {"", "Strada Farului", "", "Turda"});

    IS(A + "Do you mean Strada Salcâmilor in Copăceni?", {"", "Strada Salcâmilor", "", "Turda"});     // only in the village beside it
    IS(A + "Do you mean Strada Nicolae Galea in Copăceni?", {"", "Strada Nicolae Cânea", "", "Copăceni"});
    // The street is in one of two of a name: which one that is, is said; not where the car is in it, nor of a city with a small namesake whose house is there.
    IS(C + "Strada Nicolae Galea, Copăceni | There is another Copăceni; this one is near Turda, 48 kilometres from here.", {"", "Strada Nikolae Galea", "", "Copăceni"});
    IS(C + "Strada Salcâmilor 2, Copăceni | Number 4 isn't on the map, so it goes to number 2. There is another Copăceni; this one is near Turda, 48 kilometres from here.", {"", "Strada Salcâmilor", "4", "Copăceni"});
    IS(A + "Do you mean Strada Salcâmilor in Copăceni?", {"", "Strada Salcâmilor", "80", "Copăceni"});
    IS(C + "Calea Victoriei 12, București", {"", "Calea Victoriei", "12", "Bucharest"});
    IS(C + "Strada Lipscani, București | Number 5 isn't on the map, so it goes to the street. There is another București; this one is 65 kilometres from here.", {"", "Strada Lipscani", "5", "Bucharest"});
    is(told(*land, {"", "Strada Nicolae Galea", "", "Copăceni"}, Point{60.4201, 10.1501}), C + "Strada Nicolae Galea, Copăceni", __LINE__);

    // The house: that one, with its letter, between two that are known, a name that has a number itself; else the nearest, or the street, and it is said.
    IS(C + "Strada Lalelelor 12A, Timișoara", {"", "Strada Lalelelor", "12 a", ""});
    IS(C + "Strada Lalelelor 12A, Timișoara", {"strada lalelelor 12 a", "", "", ""});
    IS(C + "Strada Lalelelor 12, Timișoara | Number 14 isn't on the map, so it goes to number 12.", {"", "Strada Lalelelor", "14", ""});
    IS(C + "Strada Lalelelor 12, Timișoara | Number 12C isn't on the map, so it goes to number 12.", {"", "Strada Lalelelor", "12C", ""});
    IS(C + "Calea Lipovei 12, Timișoara", {"", "Calea Lipovei", "12", ""});
    IS(C + "Strada 1 Decembrie 1918, Timișoara", {"", "1 Decembrie 1918", "", ""});
    IS(C + "Strada 1 Decembrie 1918 3, Timișoara", {"strada 1 decembrie 1918 nr 3", "", "", ""});
    IS(C + "Strada 1 Decembrie 1918 3, Timișoara", {"", "1 Decembrie 1918", "3", ""});
    IS(C + "Strada Unirii, Turda | Number 9 isn't on the map, so it goes to the street.", {"", "Strada Unirii", "9", "Turda"});
    is(told(*land, {"", "", "44", "Poiana"}, Point{60.05, 10.29}), C + "Poiana 44, near Timișoara", __LINE__);

    // Things: a kind near me, there, in a town; one by its name.
    IS(C + "Nearfuel, Timișoara", {"fuel", "", "", ""});
    IS(C + "Nearfuel, Timișoara", {"the nearest petrol station", "", "", ""});
    IS(C + "Nearfuel, Timișoara", {"Tankstelle", "", "", ""});
    IS(C + "Turdafuel, Turda", {"fuel", "", "", "Turda"});
    is(told(*land, {"fuel", "", "", ""}, Point{60.0, 10.0}, Point{60.4, 10.15}), C + "Turdafuel, Turda", __LINE__);
    IS(C + "Farmacia Verde, Cluj-Napoca", {"farmacie", "", "", "Cluj"});
    IS(C + "Muzeul Satului, București", {"Muzeul Satului", "", "", ""});
    IS(C + "Hotel Continental, Cluj-Napoca", {"hotel continental", "", "", "Cluj"});
    IS("nothing", {"", "", "", ""});

    // Where the house is, and not only what it is called.
    Whither w;
    w.street = "Strada Victoriei", w.number = "14", w.town = "Turda";
    const auto at = land->where(w, [] { return false; }).found.at(0).place;
    near(at.latitude, 60.3999, __LINE__), near(at.longitude, 10.1488, __LINE__);

    // A map from before 0.4.0: everything but the numbers.
    const auto old = bundleFinder(argv[2]);
    is(told(*old, {"", "West Road", "12", "Probstadt"}, Point{59.92, 10.75}), C + "West Road, Probstadt | Number 12 isn't on the map, so it goes to the street.", __LINE__);
    is(told(*bundleFinder("/nowhere"), {"Turda", "", "", ""}), "nothing", __LINE__);

    if (sound("timoshara") != "timosara" || misheard("timosara", "timisoara") > 1 || misheard("turda", "arad") < 2) ++bad, std::fprintf(stderr, "FAIL how it sounds\n");
    if (distance(40) != "50 metres" || distance(980) != "1 kilometre" || distance(3400) != "3.4 kilometres" || distance(547600) != "548 kilometres" || duration(20) != "1 minute" || duration(22300) != "6 hours 10 minutes")
        ++bad, std::fprintf(stderr, "FAIL distance or duration\n");
    if (!bad) std::puts("PASS WH-01 the one that is meant, or a question; never a wrong town silently; the house, or the nearest that is known, and it is said");
    return bad != 0;
}
