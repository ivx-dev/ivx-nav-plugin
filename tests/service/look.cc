// look MAPS LAT LON WORDS...: each of WORDS looked for near there; what is found, and its time. For measuring.
#include "impl/Search.hh"

#include <chrono>
#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv) {
    if (argc < 5) return 2;
    using namespace system_navigation;
    const auto search = bundleSearch(argv[1]);
    const Point near{std::atof(argv[2]), std::atof(argv[3])};
    for (int i = 4; i < argc; ++i) {
        double ms[2];
        std::vector<system_navigation_NavPlace> found;
        for (double& m : ms) {
            const auto start = std::chrono::steady_clock::now();
            found = search->find({argv[i], near}, [] { return false; });
            m = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        }
        std::printf("%s (%.1f ms, again %.1f)\n", argv[i], ms[0], ms[1]);
        for (const auto& p : found) std::printf("    %s | %s | %.1f km\n", p.name, p.where, length(near, {p.latitude, p.longitude}) / 1000);
    }
}
