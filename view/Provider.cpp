#include "Provider.h"

#include <QFile>
#include <QRegularExpression>
#include <QUrl>
#include <algorithm>
#include <atomic>
#include <cstdio>

namespace navigation {
namespace {
std::atomic<int> sent = 0, held = 0;
constexpr auto Host = "api.mapbox.com";
constexpr unsigned CacheBytes = 50 * 1024 * 1024;
}  // namespace

QMapLibre::Settings settings(const Provider& provider) {
    QMapLibre::Settings s(provider.mapbox() ? QMapLibre::Settings::MapboxProvider : QMapLibre::Settings::NoProvider);
    // In memory: Mapbox lets tiles be kept 30 days on the device, and nothing here would delete them then.
    s.setCacheDatabasePath(":memory:");
    s.setCacheDatabaseMaximumSize(CacheBytes);
    if (provider.mapbox()) s.setApiKey(provider.token);
    const bool open = provider.mapbox() && !provider.token.isEmpty();
    s.setResourceTransform([open](const std::string& address) -> std::string {
        const QUrl url(QString::fromStdString(address));
        if (open && url.scheme() == "https" && url.host() == Host && sent.fetch_add(1) < Most) return address;
        ++held;
        return "qrc:/held";  // there is no such file, and to look for it asks nobody
    });
    return s;
}

int requests() { return std::min(sent.load(), Most); }
int refused() { return held; }

QString fault(const QString& said) {
    if (sent >= Most) return "limit";
    if (said.contains("HTTP status code")) return said.endsWith("status code 0") ? "network" : "refused";
    return said.startsWith("loading style failed") ? "network" : "style";
}

QString token(const QString& file) {
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.read(1024)).trimmed() : QString();
}

QString clean(QString message) {
    static const QRegularExpression in(R"((access_token=)[^&\s"']+|\b[ps]k\.[A-Za-z0-9_.\-]+)");
    return message.replace(in, "\\1[token]");
}

void quiet() {
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& message) {
        std::fprintf(stderr, "%s\n", qPrintable(clean(message)));
    });
}

}  // namespace navigation
