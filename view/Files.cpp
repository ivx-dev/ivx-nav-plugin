#include "Files.h"

#include <QFile>
#include <QFileInfo>
#include <QUrl>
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

QString style(const QString& address) {
    const QUrl url(address);
    if (url.scheme() != "file" && url.scheme() != "qrc") {
        ++s_held;
        return {};
    }
    QFile file(url.scheme() == "qrc" ? ":" + url.path() : url.toLocalFile());
    if (!file.open(QIODevice::ReadOnly)) return {};
    const QString maps = QFileInfo(file.fileName()).absolutePath().section('/', 0, -4);
    return QString::fromUtf8(file.readAll()).replace("file:///MAPS/", "file://" + maps + "/");
}

}  // namespace navigation
