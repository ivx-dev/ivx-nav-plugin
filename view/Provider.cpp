#include "Provider.h"

#include <QFile>
#include <QRegularExpression>
#include <QUrl>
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
        if (open && url.scheme() == "https" && url.host() == Host) {
            ++sent;
            return address;
        }
        ++held;
        return "https://held.invalid/";  // RFC 2606: no such host, ever
    });
    return s;
}

int requests() { return sent; }
int refused() { return held; }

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
