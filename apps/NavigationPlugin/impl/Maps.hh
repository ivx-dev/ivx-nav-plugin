// The maps of this car by region: those that are there, the list of those that can be loaded, and the loading. The network is met here and nowhere
// else, on a thread of its own, and only after a person pressed: `look` and `load` are the two.
#pragma once

#include "impl/Index.hh"
#include "impl/Router.hh"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace system_navigation {

struct MapHere {
    std::string region, version, path;
    bool disk = false;                                // a disk of the car's: read only, and not ours to remove
    uint64_t size = 0;
    double west = 0, south = 0, east = -1, north = -1;   // none known: it is nowhere
    bool has(Point p) const { return p.longitude >= west && p.longitude <= east && p.latitude >= south && p.latitude <= north; }
};

class Maps {
public:
    struct Places {
        std::string disk = "/data/maps/current";      // one map (maps/disk.sh)
        std::string own = "/data/ivx-maps";           // the plugin's: made by the car's software, or it is missing
        std::string market = "/etc/ivx/maps.json", trust = "/security-zone/trust/release", tool = "mender-artifact";
        uint64_t free = uint64_t(1) << 30;            // bytes that stay free there at every moment: others live on that disk
        int again = 5000;                             // ms until a server that did not answer is asked again, then twice as long, to a minute
    };
    enum class Why { None, NoFolder, NoServer, NotReached, Refused, Ended, NoRoom, Broken, NotThere, NotWritten, Guiding };
    struct Loading {
        std::string region, name, version;
        uint64_t size = 0, taken = 0;
        bool going = false, checking = false;         // not going: it was stopped, or could not go on; what came is kept
    };
    struct Now {
        bool folder = false, looking = false;
        Index index;
        std::optional<Loading> loading;
        Why why = Why::None;                          // of the last thing that was asked for, and of which region
        std::string region;
        uint64_t needs = 0, has = 0;                  // NoRoom
    };

    // `changed` is called on its thread: something of now() or here() is another.
    // `said`: a line for the log, of a map that a person loads (false: it went wrong). It has the region's id, its version and size, and never an address.
    using Said = std::function<void(bool well, const std::string& line)>;
    Maps(Places places, std::function<void()> changed, Said said);
    ~Maps();                                          // within half a second; what is loading goes on at the next start
    Maps(const Maps&) = delete;

    std::vector<MapHere> here() const;                // reads the disk
    Now now() const;

    // Each returns at once. False: not now (one is loading), or there is no such thing.
    bool look();
    bool load(const std::string& region);
    bool stop();
    bool drop(const std::string& region);             // what came of one that is not going on
    bool remove(const MapHere& map);                  // it is gone for here() when this returns
    void explain(Why why, const std::string& region);

    std::string chosen() const;                       // the path of the one a person chose; empty: none
    bool choose(const std::string& path);             // empty: none any more

private:
    struct Part;                                      // what is loading, as it is kept
    void run();
    void lookNow(std::unique_lock<std::mutex>& lock);
    void loadNow(std::unique_lock<std::mutex>& lock);
    void finish(std::unique_lock<std::mutex>& lock, Why why, bool keep);
    void say(const std::string& region, const std::string& version, uint64_t size, const char* what, Why why = Why::None) const;
    bool keepPart();
    bool away(const std::string& path);
    std::string at(const char* name) const { return m_places.own + "/" + name; }

    const Places m_places;
    const std::function<void()> m_changed;
    const Said m_said;
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    Now m_now;
    std::unique_ptr<Part> m_part;
    std::atomic<bool> m_ending{false}, m_stop{false};
    bool m_look = false, m_sweep = true;
    int m_wait = 0;                                   // ms until it is tried again; 0: at once
    std::thread m_thread;                             // the last: it uses all of them
};

}  // namespace system_navigation
