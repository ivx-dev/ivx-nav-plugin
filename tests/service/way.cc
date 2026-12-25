// way MAPS LAT LON LAT LON [TIMES]: one way asked of the presenter's router, its time and the process's memory. For
// measuring, under a bound: systemd-run --user --scope -p MemoryMax=1G -p MemorySwapMax=0 -- bazel-bin/tests/service/way ...
#include "impl/Router.hh"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

static long kilobytes(const char* what) {
    std::ifstream in("/proc/self/status");
    for (std::string line; std::getline(in, line);)
        if (line.rfind(what, 0) == 0) return std::atol(line.c_str() + std::string(what).size());
    return 0;
}
int main(int argc, char** argv) {
    if (argc < 6) return 2;
    const auto router = system_navigation::valhallaRouter(argv[1]);
    system_navigation_NavPlace to{};
    to.latitude = std::atof(argv[4]), to.longitude = std::atof(argv[5]);
    for (int i = 0, times = argc > 6 ? std::atoi(argv[6]) : 3; i < times; ++i) {
        const auto start = std::chrono::steady_clock::now();
        const auto p = router->plan({std::atof(argv[2]), std::atof(argv[3])}, -1, to, [] { return false; });
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        std::printf("%.1f ms: problem %d, %u m, %u s, %zu points, %zu manoeuvres; now %ld MB of its own and %ld MB of files, at most %ld MB together\n", ms,
                    int(p.problem), p.route.metres, p.route.seconds, p.route.points.size(), p.route.manoeuvres.size(),
                    kilobytes("RssAnon:") / 1024, kilobytes("RssFile:") / 1024, kilobytes("VmHWM:") / 1024);
    }
}
