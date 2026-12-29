// The names to look for, of the bundle (MAPS/search.sqlite, made by maps/search.py). What is looked for is written nowhere.
#pragma once

#include "impl/Router.hh"

#include <optional>

namespace system_navigation {

struct Wanted {
    std::string words;
    std::optional<Point> near;                                       // the car, while it is known where it is
};
struct Search {
    virtual ~Search() = default;
    virtual std::vector<system_navigation_NavPlace> find(const Wanted& wanted, const std::function<bool()>& given_up) = 0;
};
// Opens nothing before the first question; without the file it finds nothing.
std::unique_ptr<Search> bundleSearch(const std::string& maps);
bool searchable(const std::string& maps);                            // it has such an index, which this can read
std::string fold(const std::string& text);                           // small, without accents: "Bäckerstraße", "backerstrasse"
double slips(const std::string& typed, const std::string& word);     // letters wrong, missing, too many or swapped; those not typed yet count little

}  // namespace system_navigation
