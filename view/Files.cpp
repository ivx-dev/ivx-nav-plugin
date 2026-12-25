#include "Files.h"

#include <atomic>
#include <string_view>

namespace navigation {
namespace {
std::atomic<int> s_held = 0;
}

QMapLibre::Settings settings() {
    QMapLibre::Settings s(QMapLibre::Settings::NoProvider);
    s.setCacheDatabasePath(":memory:");  // the files are here already
    s.setResourceTransform([](const std::string& address) -> std::string {
        for (const std::string_view here : {"file:///", "pmtiles://file:///"})
            if (address.starts_with(here)) return address;
        ++s_held;
        return "qrc:/held";  // there is no such file, and to look for it asks nobody
    });
    return s;
}

int held() { return s_held; }

}  // namespace navigation
