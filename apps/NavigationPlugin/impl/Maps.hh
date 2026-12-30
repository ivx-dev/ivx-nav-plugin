// The maps of this car by region: those that are there, the list of those that can be loaded, and the loading. The network is met here and nowhere
// else, on a thread of its own, and only after a person pressed: `look` and `load` are the two.
#pragma once

#include "impl/Depot.hh"
#include "impl/Index.hh"
#include "impl/Router.hh"

#include <algorithm>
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

// A search alone, beside a map: names and house numbers newer than the map's own. In a folder that a plugin from before 0.4.1 does not look into.
struct SearchHere {
    std::string region, version, path;
    std::vector<std::string> fits;                    // the versions of the region's map that it is for
    uint64_t size = 0;
    bool fit(const MapHere& map) const { return map.region == region && std::find(fits.begin(), fits.end(), map.version) != fits.end(); }
};

class Maps {
public:
    struct Places {
        std::string disk = "/data/maps/current";      // one map (maps/disk.sh)
        std::string own = "/data/ivx-maps";           // the plugin's: made by the car's software, or it is missing
        std::string depot = "/run/ivx-navigation-maps.sock";   // Depot.hh; brought by the car's software
        std::string market = "/etc/ivx/maps.json", trust = "/security-zone/trust/release", tool = "mender-artifact";
        uint64_t free = uint64_t(1) << 30;            // bytes that stay free there at every moment: others live on that disk
        std::function<bool(const std::string&)> reads;   // whether the search in this folder can be used (Search.hh, searchable)
        int again = 5000;                             // ms until a server that did not answer is asked again, then twice as long, to a minute
    };
    enum class Why { None, NoFolder, NoServer, NotReached, Refused, Ended, NoRoom, Broken, NotThere, NotWritten, Guiding, NoFit };
    struct Loading {
        std::string region, name, version;
        uint64_t size = 0, taken = 0;
        bool part = false;                            // a search alone
        bool going = false, checking = false;         // not going: it was stopped, or could not go on; what came is kept
    };
    struct Now {
        bool folder = false, looking = false;
        Index index;
        std::optional<Loading> loading;
        Why why = Why::None;                          // of the last thing that was asked for, and of which region
        std::string region;
        bool part = false;                            // of its search alone
        uint64_t needs = 0, has = 0;                  // NoRoom
    };

    // `changed` is called on its thread: something of now() or here() is another.
    // `said`: a line for the log, of a map that a person loads (false: it went wrong). It has its day and what became of it: no region, no size, no address.
    using Said = std::function<void(bool well, const std::string& line)>;
    Maps(Places places, std::function<void()> changed, Said said);
    ~Maps();                                          // within half a second; what is loading goes on at the next start
    Maps(const Maps&) = delete;

    std::vector<MapHere> here() const;                // reads the disk
    std::vector<SearchHere> searches() const;         // the same; those that can be used
    static const SearchHere* searchFor(const std::vector<SearchHere>& of, const MapHere& map);     // the newest that fits; none: the map's own is used
    Now now() const;

    // Each returns at once. False: not now (one is loading), or there is no such thing.
    bool look();
    bool load(const std::string& region, bool part = false);
    bool stop();
    bool drop(const std::string& region, bool part = false);   // what came of one that is not going on
    bool remove(const MapHere& map);                  // it is gone for here() when this returns, and a search with it that fits no other
    void explain(Why why, const std::string& region, bool part = false);

    std::string chosen() const;                       // the path of the one a person chose; empty: none
    bool choose(const std::string& path);             // empty: none any more

private:
    struct Part;                                      // what is loading, as it is kept
    void run();
    void lookNow(std::unique_lock<std::mutex>& lock);
    void loadNow(std::unique_lock<std::mutex>& lock);
    void finish(std::unique_lock<std::mutex>& lock, Why why, bool keep);
    void say(const std::string& version, const char* what, Why why = Why::None, bool part = false) const;
    bool depot() const;                               // the station's depot has answered this car once
    Why listNow(Index& index, uint64_t had);
    std::optional<Why> provenNow(Part& part, const std::function<bool()>& given_up);
    void tidy();                                      // the searches that are no map's any more go
    bool keepPart();
    bool away(const std::string& path);
    std::string at(const char* name) const { return m_places.own + "/" + name; }

    const Places m_places;
    const Depot m_depot{m_places.depot};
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
