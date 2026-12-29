// The one place that a person means who says it, or what to ask them. Not Search.hh's list to choose from with a finger: this decides, by what is
// written in README.md ("What is clear"), and never for the wrong town without a word. Of the bundle's index, on the unit; written nowhere.
#pragma once

#include "impl/Router.hh"

#include <optional>

namespace system_navigation {

struct Whither {                                                     // each as it was heard, in any language and with slips; empty: not said
    std::string place, street, number, town;                         // a place alone may be a whole address
    std::optional<Point> here, destination;
    bool near_destination = false;
};
struct Target {
    system_navigation_NavPlace place{};                              // a house with its number
    double away = -1;                                                // metres from the car; -1: not known
    bool settlement = false;
    std::string name;                                                // without a number
    enum class House { NotAsked, There, Other, Street } house = House::NotAsked;     // Other: the nearest that is known; Street: none is
    std::string other;                                               // the number that it is instead
    std::string namesake;                                            // "There is another Turda; this one is near Cluj-Napoca, 45 kilometres from here."; empty: nothing to say
};
struct Where {
    enum class Is {
        Nothing,                                                     // nothing was said that can be looked for
        Clear,                                                       // found[0]
        Which,                                                       // one of these (three at the most)
        WhichTown,                                                   // a street of so many towns that the town is to be said; found: the nearest
        NoTown,                                                      // none is called `town`
        NotThere,                                                    // no such thing; found: the town alone, where that was found
    } is = Is::Nothing;
    std::vector<Target> found;
    std::string asked, town;                                         // what was not found, as it was said; and in which town, by its name
    std::string number;                                              // the house's that was asked for
};
struct Finder {
    virtual ~Finder() = default;
    virtual Where where(const Whither& wish, const std::function<bool()>& given_up) = 0;
};
std::unique_ptr<Finder> bundleFinder(const std::string& maps);       // as bundleSearch

std::string sound(const std::string& folded);                        // how it is heard: "timoshara" and "timisoara" come near each other
double misheard(const std::string& a, const std::string& b);         // of two sounds: a vowel or a like letter (b, p) is half a slip

// What she says of it, in English: her model says it in the person's language.
std::string question(const Where& where);                            // of all but Clear and Nothing
std::string houseNote(const Target& target, const std::string& number);                           // "Number 14 isn't on the map, so it goes to number 12.", and the namesake; empty: there is none
std::string name(const Target& target);                              // "Strada Lalelelor 12, Turda"
std::string distance(double metres);                                 // "650 metres", "3.4 kilometres", "548 kilometres"
std::string duration(uint32_t seconds);                              // "8 minutes", "1 hour 20 minutes"

}  // namespace system_navigation
