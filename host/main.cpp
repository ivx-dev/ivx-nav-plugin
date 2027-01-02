// The host application: the view on the build machine, outside any image, with a stand-in shell and a played drive.
// --seconds measures: the frames while the map follows the drive, memory, the time to the first map. --grab saves the picture at its end.
#include "Drive.h"
#include "Files.h"
#include "Items.h"
#include "MapCanvas.h"
#include "Town.h"

#include <QCommandLineParser>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>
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
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    QGuiApplication app(argc, argv);
    QCommandLineParser args;
    args.addHelpOption();
    args.addOptions({{"view", "pane, full or card", "name", "pane"},
                     {"width", "of the place: 455, 640, 910, 1280 in the pane, 439, 894 in the middle", "px", "1280"},
                     {"height", "of it: 400 in the pane, 326 in the middle, 56 for the card", "px", "400"},
                     {"maps", "a region made by maps/build.sh", "folder", "/bigdata/work/nav/maps/romania"}, {"light", "the light theme"}, {"browse", "no destination yet"},
                     {"search", "the search open with these words", "words"}, {"turned", "the heading is up"}, {"tilted", "3D"}, {"zoom", "3 to 18", "n"},
                     {"map", "region, town (invented), day, or the address of a style's file", "name", "region"},
                     {"at", "where the drive begins", "m", "0"}, {"speed", "metres a second", "m/s", "13.9"},
                     {"rate", "positions a second", "n", "10"}, {"still", "do not drive"}, {"lost", "the position is lost"},
                     {"from", "so wide at first, then the whole width: the time to its first map", "px"}, {"overview", "the whole way"}, {"grab", "save a picture and end", "file"}, {"seconds", "measure so long and end", "s"}});
    args.process(app);

    QString style = args.value("map");
    const bool region = style == "region";
    if (style == "town" || style == "day") style = town::style(style == "town");
    if (region) style = QUrl::fromLocalFile(args.value("maps") + (args.isSet("light") ? "/share/styles/3d" : "/share/styles/night") + "/style.json").toString();

    navigation_items();
    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.setInitialProperties({{"view", args.value("view")}, {"mapStyle", style}, {"dark", !args.isSet("light")}, {"from", args.value("from").toInt()}, {"query", args.value("search")}, {"turned", args.isSet("turned")}, {"tilted", args.isSet("tilted")}, {"zoom", args.value("zoom").toInt()}, {"width", args.value("width").toInt()}, {"height", args.value("height").toInt()}});
    engine.loadFromModule("NavigationHost", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    auto* drive = window->property("drive").value<Drive*>();
    auto* map = window->findChild<navigation::MapCanvas*>();
    if (region && !drive->load(args.value("maps") + "/routes")) {
        std::fprintf(stderr, "no maps in %s: maps/build.sh makes them, --map town needs none\n", qPrintable(args.value("maps")));
        return 2;
    }
    if (args.isSet("browse") || args.isSet("search")) drive->ask("stop", {});
    drive->setProperty("speed", args.value("speed").toDouble());
    drive->setProperty("rate", args.value("rate").toInt());
    drive->setMetres(args.value("at").toDouble());
    drive->setLost(args.isSet("lost"));
    drive->setRunning(!args.isSet("still") && !args.isSet("browse") && !args.isSet("search"));
    if (args.isSet("from")) {
        QTimer::singleShot(2000, window, [window] {
            const double before = memory("Pss:");
            static QElapsedTimer since;
            since.start();
            QMetaObject::invokeMethod(window, "widen");
            auto* map = window->findChild<navigation::MapCanvas*>();
            if (!map) return QCoreApplication::exit(1);
            QObject::connect(map, &navigation::MapCanvas::loadedChanged, window, [before, map] {
                if (!map->loaded()) return;
                std::printf("the map is there %lld ms after the place was widened; memory %.0f MiB Pss before, %.0f after\n",
                            static_cast<long long>(since.elapsed()), before, memory("Pss:"));
                QCoreApplication::exit(0);
            });
        });
        return app.exec();
    }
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
    static int drawn = 0;       // pictures of the map: fewer than the screen's, or none
    const auto measure = [&, window, length] {
        QTimer::singleShot(500, window, [&, window, length] {
            if (args.isSet("overview") && window->findChild<navigation::MapCanvas*>()) window->findChild<navigation::MapCanvas*>()->overview();
            cpu = std::clock();
            if (map) drawn = map->drawn();
            counting = true;
            QTimer::singleShot(length, window, [&, window, length] {
                counting = false;
                const double load = 100.0 * double(std::clock() - cpu) / CLOCKS_PER_SEC / (length / 1000.0);
                const QImage picture = args.isSet("grab") ? window->grabWindow() : QImage();
                std::printf("%dx%d: first map %lld ms; %zu frames in %.1f s, %d of them with a new map; between frames p50 %.1f, p95 %.1f, p99 %.1f, most %.1f ms; "
                            "scene and map p50 %.1f, p95 %.1f, most %.1f ms; %.0f %% of one core; memory %.0f MiB Pss, %.0f MiB Rss; "
                            "%d addresses held back\n",
                            window->width(), window->height(), static_cast<long long>(first), between.size(), length / 1000.0, map ? map->drawn() - drawn : 0, part(between, .5), part(between, .95),
                            part(between, .99), part(between, 1), part(work, .5), part(work, .95), part(work, 1), load, memory("Pss:"), memory("Rss:"),
                            navigation::held());
                std::fflush(stdout);
                QCoreApplication::exit(!args.isSet("grab") || picture.save(args.value("grab")) ? 0 : 1);
            });
        });
    };
    if (!map) measure();
    else {
        const auto look = [&, map, measure] {
            if (first >= 0 || (!map->loaded() && !map->failed())) return;
            first = begun.elapsed();  // or the time to say why there is none
            measure();
        };
        QObject::connect(map, &navigation::MapCanvas::loadedChanged, window, look);
        look();
        QTimer::singleShot(30000, window, [] { if (first < 0) { std::fprintf(stderr, "no map in 30 s\n"); QCoreApplication::exit(3); } });
    }
    return app.exec();
}
