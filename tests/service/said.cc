// said MAPS LAT LON < LINES: each line PLACE|STREET|NUMBER|TOWN as a person says them near there; what is meant or asked, where it is, and the time.
// For measuring (README.md, "House numbers").
#include "impl/Where.hh"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>

int main(int argc, char** argv) {
    if (argc != 4) return 2;
    using namespace system_navigation;
    const auto finder = bundleFinder(argv[1]);
    for (std::string line; std::getline(std::cin, line);) {
        std::istringstream in(line);
        Whither w;
        std::getline(in, w.place, '|'), std::getline(in, w.street, '|'), std::getline(in, w.number, '|'), std::getline(in, w.town, '|');
        w.here = Point{std::atof(argv[2]), std::atof(argv[3])};
        const auto start = std::chrono::steady_clock::now();
        const auto is = finder->where(w, [] { return false; });
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        const auto* one = is.found.empty() ? nullptr : &is.found[0];
        std::printf("%d|%d|%s|%s|%.5f|%.5f|%.0f|%s\n", int(is.is), one ? int(one->house) : 0, one ? name(*one).c_str() : "", one ? one->other.c_str() : "", one ? one->place.latitude : 0,
                    one ? one->place.longitude : 0, ms, (is.is == Where::Is::Clear ? houseNote(is.found[0], is.number) : question(is)).c_str());
    }
}
