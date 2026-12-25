// The host application: the view on the build machine, outside any image, with a stand-in shell and a played drive.
// --seconds measures: the frames while the map follows the drive, memory, the time to the first map, what was asked of
// the network. --grab saves the picture at its end.
#include "Drive.h"
#include "MapCanvas.h"
#include "Town.h"

#include <QCommandLineParser>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <ctime>
#include <vector>

namespace {
double memory(const char* what) {  // MiB, as the kernel says it
    QFile f("/proc/self/smaps_rollup");
    if (!f.open(QIODevice::ReadOnly)) return -1;
    for (const auto& line : f.readAll().split('\n'))
        if (line.startsWith(what)) return line.simplified().split(' ').value(1).toDouble() / 1024;
    return -1;
}
double part(std::vector<double> all, double p) {
    if (all.empty()) return -1;
    std::sort(all.begin(), all.end());
    return all[size_t(p * double(all.size() - 1))];
}
}  // namespace

int main(int argc, char** argv) {
    QElapsedTimer begun;
    begun.start();
    navigation::quiet();
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    QGuiApplication app(argc, argv);
    QCommandLineParser args;
    args.addHelpOption();
    args.addOptions({{"view", "pane, full or card", "name", "pane"},
                     {"width", "of the place: 455, 640, 910, 1280 in the pane, 439, 894 in the middle", "px", "1280"},
                     {"height", "of it: 400 in the pane, 326 in the middle, 56 for the card", "px", "400"},
                     {"map", "town (invented, no network), day, or a style's address; mapbox: Mapbox's navigation at night", "name", "town"},
                     {"token", "the file with Mapbox's token, outside the repository", "file", QDir::homePath() + "/.config/ivx/mapbox-token"},
                     {"at", "where the drive begins", "m", "0"}, {"speed", "metres a second", "m/s", "13.9"},
                     {"rate", "positions a second", "n", "10"}, {"still", "do not drive"}, {"lost", "the position is lost"},
                     {"overview", "the whole way"}, {"grab", "save a picture and end", "file"}, {"seconds", "measure so long and end", "s"}});
    args.process(app);

    QString style = args.value("map");
    if (style == "town" || style == "day") style = town::style(style == "town");
    if (style == "mapbox") style = "mapbox://styles/mapbox/navigation-night-v1";
    if (style.startsWith("mapbox://")) {
        const QString token = navigation::token(args.value("token"));
        if (token.isEmpty()) std::fprintf(stderr, "no token in %s: Mapbox's map needs one, --map town does not\n", qPrintable(args.value("token")));
        navigation::MapCanvas::setProviderToken(token);
    }

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.setInitialProperties({{"view", args.value("view")}, {"mapStyle", style}, {"width", args.value("width").toInt()}, {"height", args.value("height").toInt()}});
    engine.loadFromModule("NavigationHost", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    auto* drive = window->property("drive").value<Drive*>();
    auto* map = window->findChild<navigation::MapCanvas*>();
    drive->setProperty("speed", args.value("speed").toDouble());
    drive->setProperty("rate", args.value("rate").toInt());
    drive->setMetres(args.value("at").toDouble());
    drive->setLost(args.isSet("lost"));
    drive->setRunning(!args.isSet("still"));
    if (!args.isSet("seconds") && !args.isSet("grab")) return app.exec();

    static qint64 first = -1;
    static std::vector<double> between, work;
    static QElapsedTimer frame, busy;
    static std::atomic<bool> counting = false;
    // The scene's thread; what it writes is read after `counting` is off and the window's last frame.
    QObject::connect(window, &QQuickWindow::beforeSynchronizing, window, [] { busy.start(); }, Qt::DirectConnection);
    QObject::connect(window, &QQuickWindow::afterRendering, window, [] { if (counting) work.push_back(busy.nsecsElapsed() / 1e6); }, Qt::DirectConnection);
    QObject::connect(window, &QQuickWindow::frameSwapped, window, [] {
        if (counting && frame.isValid()) between.push_back(frame.nsecsElapsed() / 1e6);
        frame.start();
    }, Qt::DirectConnection);

    const int length = int((args.isSet("seconds") ? args.value("seconds").toDouble() : 1.0) * 1000);
    static std::clock_t cpu;
    const auto measure = [&, window, length] {
        QTimer::singleShot(500, window, [&, window, length] {
            if (args.isSet("overview") && window->findChild<navigation::MapCanvas*>()) window->findChild<navigation::MapCanvas*>()->overview();
            cpu = std::clock();
            counting = true;
            QTimer::singleShot(length, window, [&, window, length] {
                counting = false;
                const double load = 100.0 * double(std::clock() - cpu) / CLOCKS_PER_SEC / (length / 1000.0);
                const QImage picture = args.isSet("grab") ? window->grabWindow() : QImage();
                std::printf("%dx%d: first map %lld ms; %zu frames in %.1f s; between frames p50 %.1f, p95 %.1f, p99 %.1f, most %.1f ms; "
                            "scene and map p50 %.1f, p95 %.1f, most %.1f ms; %.0f %% of one core; memory %.0f MiB Pss, %.0f MiB Rss; "
                            "network: %d asked, %d held back\n",
                            window->width(), window->height(), static_cast<long long>(first), between.size(), length / 1000.0, part(between, .5), part(between, .95),
                            part(between, .99), part(between, 1), part(work, .5), part(work, .95), part(work, 1), load, memory("Pss:"), memory("Rss:"),
                            navigation::requests(), navigation::refused());
                std::fflush(stdout);
                QCoreApplication::exit(!args.isSet("grab") || picture.save(args.value("grab")) ? 0 : 1);
            });
        });
    };
    if (!map) measure();
    else {
        const auto look = [&, map, measure] {
            if (first >= 0 || (!map->loaded() && map->fault().isEmpty())) return;
            first = begun.elapsed();  // or the time to say why there is none
            measure();
        };
        QObject::connect(map, &navigation::MapCanvas::loadedChanged, window, look);
        look();
        QTimer::singleShot(30000, window, [] { if (first < 0) { std::fprintf(stderr, "no map in 30 s\n"); QCoreApplication::exit(3); } });
    }
    return app.exec();
}
