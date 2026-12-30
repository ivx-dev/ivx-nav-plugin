#include "impl/Maps.hh"

#include "impl/Package.hh"

#include <curl/curl.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>

namespace system_navigation {
namespace {

namespace fs = std::filesystem;
using Why = Maps::Why;
constexpr uint64_t Mark = 32u << 20;                  // bytes of a package between two moments from which it can go on after a start

std::string text(const std::string& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
bool down(const std::string& path) {                  // onto the disk
    const int f = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    const bool good = f >= 0 && ::fsync(f) == 0;
    if (f >= 0) ::close(f);
    return good;
}
bool put(const std::string& file, const std::string& what) {   // whole or not at all
    const std::string next = file + ".new";
    {
        std::ofstream out(next, std::ios::binary | std::ios::trunc);
        out << what;
        if (!out.flush()) return false;
    }
    return down(next) && ::rename(next.c_str(), file.c_str()) == 0;
}
void gone(const std::string& path) {
    std::error_code any;
    fs::remove_all(path, any);
}
uint64_t room(const std::string& folder) {
    struct statvfs is {};
    return ::statvfs(folder.c_str(), &is) ? 0 : uint64_t(is.f_bavail) * is.f_frsize;
}

// The folder as a map; none: it is none. Its bounds are in the head of tiles.pmtiles (PMTiles v3: west, south, east, north, in 1e-7 degrees).
std::optional<MapHere> mapIn(const std::string& path, bool disk) {
    MapHere m;
    std::istringstream line(text(path + "/version"));
    if (!(line >> m.region >> m.version)) return std::nullopt;
    m.path = path, m.disk = disk;
    std::error_code bad;
    for (const auto& one : fs::recursive_directory_iterator(path, bad))
        if (one.is_regular_file(bad)) m.size += one.file_size(bad);
    std::ifstream tiles(path + "/tiles.pmtiles", std::ios::binary);
    unsigned char head[127];
    if (tiles.read(reinterpret_cast<char*>(head), sizeof head) && !std::memcmp(head, "PMTiles\x03", 8)) {
        const auto degrees = [&](size_t at) { return int32_t(uint32_t(head[at]) | uint32_t(head[at + 1]) << 8 | uint32_t(head[at + 2]) << 16 | uint32_t(head[at + 3]) << 24) / 1e7; };
        m.west = degrees(102), m.south = degrees(106), m.east = degrees(110), m.north = degrees(114);
    }
    return m;
}

const char* word(Why why) {
    switch (why) {
        case Why::None: break;
        case Why::NoFolder: return "no_folder";
        case Why::NoServer: return "no_server";
        case Why::NotReached: return "not_reached";
        case Why::Refused: return "refused";
        case Why::Ended: return "ended";
        case Why::NoRoom: return "no_room";
        case Why::Broken: return "broken";
        case Why::NotThere: return "not_there";
        case Why::NotWritten: return "not_written";
        case Why::Guiding: return "guiding";
        case Why::NoFit: return "no_fit";
    }
    return "";
}

struct Got {
    enum Is { All, Cut, NotThere, Broken, Refused, Ours } is = Cut;   // Ours: the taker ended it
    std::string moved;
};
struct Take {
    CURL* curl;
    const std::function<bool(const char*, size_t, bool)>& to;         // the last: it begins at the beginning
    uint64_t limit, had = 0;
    bool over = false, no = false, first = true;
};
size_t taken(char* data, size_t, size_t n, void* self) {
    auto& t = *static_cast<Take*>(self);
    long status = 0;
    curl_easy_getinfo(t.curl, CURLINFO_RESPONSE_CODE, &status);
    if (status != 200 && status != 206) return (t.had += n) > 65536 ? 0 : n;
    const bool begin = std::exchange(t.first, false) && status == 200;
    if ((t.had += n) > t.limit) return t.over = true, 0;
    if (!t.to(data, n, begin)) return t.no = true, 0;
    return n;
}

// One request, which follows nothing: `moved` says where it is sent. `from`: only what is after it. `ca`: a file of whom it trusts. `pem`: these
// certificates, and then nobody else.
Got get(const std::string& url, uint64_t from, uint64_t limit, const std::string& ca, const std::function<bool()>& given_up,
        const std::function<bool(const char*, size_t, bool)>& to, const std::string& pem = "") {
    static const CURLcode once = curl_global_init(CURL_GLOBAL_DEFAULT);
    (void)once;
    const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
    const std::unique_ptr<CURLM, decltype(&curl_multi_cleanup)> multi(curl_multi_init(), curl_multi_cleanup);
    if (!curl || !multi) return {};
#if LIBCURL_VERSION_NUM >= 0x081400
    curl_multi_setopt(multi.get(), CURLMOPT_QUICK_EXIT, 1L);
#endif
    Take take{curl.get(), to, limit};
    const std::string range = std::to_string(from) + "-";
    curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_USERAGENT, "ivx-navigation");
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(curl.get(), CURLOPT_PROTOCOLS_STR, "http,https");
#endif
    curl_easy_setopt(curl.get(), CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_LIMIT, 1L);       // silence
    curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_TIME, 20L);
    if (from) curl_easy_setopt(curl.get(), CURLOPT_RANGE, range.c_str());
    if (!ca.empty()) curl_easy_setopt(curl.get(), CURLOPT_CAINFO, ca.c_str());
    if (!pem.empty()) {
        curl_blob only{const_cast<char*>(pem.data()), pem.size(), CURL_BLOB_NOCOPY};
        if (curl_easy_setopt(curl.get(), CURLOPT_CAINFO_BLOB, &only) != CURLE_OK) return {};
        curl_easy_setopt(curl.get(), CURLOPT_CAPATH, nullptr);
    }
    curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, taken);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &take);
    if (curl_multi_add_handle(multi.get(), curl.get()) != CURLM_OK) return {};
    int running = 1, left = 0;
    CURLcode result = CURLE_ABORTED_BY_CALLBACK;
    while (!given_up() && curl_multi_perform(multi.get(), &running) == CURLM_OK && running)
        if (curl_multi_poll(multi.get(), nullptr, 0, 200, nullptr) != CURLM_OK) break;
    while (const CURLMsg* m = curl_multi_info_read(multi.get(), &left))
        if (m->msg == CURLMSG_DONE) result = m->data.result;
    long status = 0;
    char* moved = nullptr;
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status);
    curl_easy_getinfo(curl.get(), CURLINFO_REDIRECT_URL, &moved);
    Got got;
    if (moved && status >= 300 && status < 400) got.moved = moved;
    curl_multi_remove_handle(multi.get(), curl.get());
    if (take.no) got.is = Got::Ours;
    else if (take.over || status == 416) got.is = Got::Broken;
    else if (status == 404 || status == 410 || status == 403 || status == 401) got.is = Got::NotThere;
    else if (!got.moved.empty()) got.is = Got::Refused;
    else if (result == CURLE_OK && (status == 200 || status == 206)) got.is = Got::All;
    return got;
}

// As the marketplace's packages (ivx-hmi market/README.md): one redirect, to https://, to a host that the signed list names, and no second.
Got follow(const std::string& url, const std::vector<std::string>& hosts, uint64_t from, uint64_t limit, const std::string& ca, const std::function<bool()>& given_up,
           const std::function<bool(const char*, size_t, bool)>& to) {
    auto got = get(url, from, limit, ca, given_up, to);
    if (got.moved.empty()) return got;
    const std::unique_ptr<CURLU, decltype(&curl_url_cleanup)> u(curl_url(), curl_url_cleanup);
    char *scheme = nullptr, *host = nullptr;
    bool good = u && curl_url_set(u.get(), CURLUPART_URL, got.moved.c_str(), 0) == CURLUE_OK && curl_url_get(u.get(), CURLUPART_SCHEME, &scheme, 0) == CURLUE_OK &&
                curl_url_get(u.get(), CURLUPART_HOST, &host, 0) == CURLUE_OK;
    good = good && !std::strcmp(scheme, "https") && std::find(hosts.begin(), hosts.end(), host) != hosts.end();
    curl_free(scheme), curl_free(host);
    if (!good) return got;
    const std::string next = std::exchange(got.moved, {});
    return get(next, from, limit, ca, given_up, to);
}

}  // namespace

// What is loading, in .loading/part: a line each. Its mark (Package.hh) is in .loading/at, its files in .loading/map.
struct Maps::Part {
    Offer offer;
    std::vector<std::string> hosts;
    std::string address;
    bool depot = false;                               // of the depot: no address, a link for each time
    bool proven = false;                              // and its small signed file has said the same, to this process
    bool going = true;
    std::unique_ptr<Unpacker> to;
    uint64_t marked = 0;

    std::string written() const {
        std::ostringstream out;
        out << "region " << offer.region << "\nname " << offer.name << "\nversion " << offer.version << "\nsha256 " << offer.sha256 << "\n" << (depot ? "depot " + offer.file : "address " + address)
            << "\nsize " << offer.size << "\nunpacked " << offer.unpacked << "\ngoing " << going << "\n";
        for (const auto& version : offer.fits) out << "fits " << version << "\n";
        for (const auto& host : hosts) out << "host " << host << "\n";
        return out.str();
    }
    static std::unique_ptr<Part> read(const std::string& from) {
        auto p = std::make_unique<Part>();
        std::istringstream in(from);
        for (std::string line; std::getline(in, line);) {
            const size_t at = line.find(' ');
            if (at == line.npos) return nullptr;
            const std::string key = line.substr(0, at), is = line.substr(at + 1);
            if (key == "region") p->offer.region = is;
            if (key == "name") p->offer.name = is;
            if (key == "version") p->offer.version = is;
            if (key == "sha256") p->offer.sha256 = is;
            if (key == "address") p->address = is;
            if (key == "depot") p->depot = true, p->offer.file = is;
            if (key == "size") p->offer.size = std::strtoull(is.c_str(), nullptr, 10);
            if (key == "unpacked") p->offer.unpacked = std::strtoull(is.c_str(), nullptr, 10);
            if (key == "going") p->going = is == "1";
            if (key == "fits") p->offer.fits.push_back(is);
            if (key == "host") p->hosts.push_back(is);
        }
        const auto& o = p->offer;
        return isRegion(o.region) && isVersion(o.version) && o.size && o.unpacked && o.sha256.size() == 64 && (p->depot ? !o.file.empty() : !p->address.empty()) ? std::move(p) : nullptr;
    }
};

Maps::Maps(Places places, std::function<void()> changed, Said said) : m_places(std::move(places)), m_changed(std::move(changed)), m_said(std::move(said)) {
    m_now.folder = ::access(m_places.own.c_str(), R_OK | W_OK | X_OK) == 0;
    ::umask(027);   // the map is drawn by the System UI, whose group the folder has (yocto/, ivx-navigation-maps.conf): it reads what is laid there
    if (m_now.folder) {
        depot() ? catalogue(text(at(".depot.json")), m_now.index) : parse(text(at(".index.json")), m_now.index);
        m_part = Part::read(text(at(".loading/part")));
        if (m_part) {
            const auto& o = m_part->offer;
            std::istringstream mark(text(at(".loading/at")));   // form, bytes of the package, ...
            uint64_t form = 0, had = 0;
            mark >> form >> had;
            m_now.loading = Loading{o.region, o.name, o.version, o.size, had, o.part(), m_part->going, false};
        } else gone(at(".loading"));
    }
    m_thread = std::thread([this] { run(); });
}

Maps::~Maps() {
    m_ending = true;
    { const std::lock_guard lock(m_mutex); }
    m_wake.notify_all();
    m_thread.join();
}

std::vector<MapHere> Maps::here() const {
    std::vector<MapHere> all;
    if (auto disk = mapIn(m_places.disk, true)) all.push_back(std::move(*disk));
    std::error_code bad;
    std::vector<std::string> own;
    for (const auto& one : fs::directory_iterator(m_places.own, bad)) {
        const auto name = one.path().filename().string();
        if (name.front() != '.' && one.is_directory(bad) && !one.is_symlink(bad)) own.push_back(one.path().string());
    }
    std::sort(own.begin(), own.end());
    for (const auto& path : own)
        if (auto map = mapIn(path, false); map && isRegion(map->region) && isVersion(map->version)) all.push_back(std::move(*map));
    return all;
}

std::vector<SearchHere> Maps::searches() const {
    std::vector<SearchHere> all;
    std::error_code bad;
    for (const auto& one : fs::directory_iterator(m_places.own, bad)) {
        if (one.path().filename().string().rfind(".search-", 0) != 0 || !one.is_directory(bad) || one.is_symlink(bad)) continue;
        SearchHere is;
        is.path = one.path().string();
        std::istringstream line(text(is.path + "/version")), fits(text(is.path + "/fits"));
        if (!(line >> is.region >> is.version) || !isRegion(is.region) || !isVersion(is.version)) continue;
        for (std::string version; fits >> version;) is.fits.push_back(version);
        is.size = fs::file_size(is.path + "/search.sqlite", bad);
        if (!bad && m_places.reads && m_places.reads(is.path)) all.push_back(std::move(is));
    }
    std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.path < b.path; });
    return all;
}

const SearchHere* Maps::searchFor(const std::vector<SearchHere>& of, const MapHere& map) {
    const SearchHere* best = nullptr;
    for (const auto& one : of)
        if (one.fit(map) && (!best || one.version > best->version)) best = &one;
    return best;
}

void Maps::tidy() {
    const auto maps = here();
    const auto all = searches();
    for (const auto& one : all)
        if (std::none_of(maps.begin(), maps.end(), [&](const auto& map) { return searchFor(all, map) == &one; }) && away(one.path)) say(one.version, "removed", Why::None, true);
}

Maps::Now Maps::now() const {
    const std::lock_guard lock(m_mutex);
    return m_now;
}

std::string Maps::chosen() const {
    std::error_code bad;
    const auto to = fs::read_symlink(at("current"), bad);
    return bad ? std::string() : to.is_absolute() ? to.string() : at(to.c_str());
}

bool Maps::choose(const std::string& path) {
    const std::string link = at("current"), next = at(".current");
    ::unlink(next.c_str());
    if (path.empty()) return ::unlink(link.c_str()) == 0 || errno == ENOENT;
    const std::string mine = m_places.own + "/";
    return ::symlink((path.rfind(mine, 0) == 0 ? path.substr(mine.size()) : path).c_str(), next.c_str()) == 0 && ::rename(next.c_str(), link.c_str()) == 0;
}

void Maps::say(const std::string& version, const char* what, Why why, bool part) const {
    const bool well = why == Why::None;
    m_said(well, (part ? "search of " : "map of ") + version + ": " + what + (well ? "" : std::string(": ") + word(why)));
}

void Maps::explain(Why why, const std::string& region, bool part) {
    const std::lock_guard lock(m_mutex);
    m_now.why = why, m_now.region = region, m_now.part = part;
}

bool Maps::look() {
    {
        const std::lock_guard lock(m_mutex);
        if (m_now.looking || (m_now.loading && m_now.loading->going)) return false;
        m_now.region.clear(), m_now.part = false;
        m_now.why = m_now.folder ? Why::None : Why::NoFolder;
        if (!m_now.folder) return true;
        m_look = m_now.looking = true;
    }
    m_wake.notify_all();
    return true;
}

bool Maps::load(const std::string& region, bool part) {
    {
        const std::lock_guard lock(m_mutex);
        if (m_now.looking || (m_now.loading && m_now.loading->going)) return false;
        const auto* offer = m_now.index.find(region, part);
        const bool same = m_part && m_part->offer.part() == part && m_part->offer.region == region && (!offer || offer->sha256 == m_part->offer.sha256);   // goes on
        if (!offer && !same) return false;
        m_now.region = region, m_now.part = part;
        m_now.why = !m_now.folder ? Why::NoFolder : Why::None;
        if (!m_now.folder) return true;
        if (!same) {
            const auto no = [&](Why why) { return m_now.why = why, say(offer->version, "failed", why, part), true; };
            if (!m_now.index.depot && today() > m_now.index.valid_until) return no(Why::Ended);
            const auto maps = part ? here() : std::vector<MapHere>();
            if (part && std::none_of(maps.begin(), maps.end(), [&](const auto& map) { return SearchHere{region, offer->version, "", offer->fits, 0}.fit(map); })) return no(Why::NoFit);
            auto next = std::make_unique<Part>();
            next->offer = *offer;
            next->hosts = m_now.index.hosts;
            next->depot = m_now.index.depot;
            next->address = next->depot ? "" : offer->url.empty() ? market(m_places.market).server + "/" + offer->file : offer->url;
            if (!next->depot && next->address.front() == '/') return no(Why::NoServer);
            m_part = std::move(next);
            m_now.loading = Loading{offer->region, offer->name, offer->version, offer->size, 0, part, true, false};
            away(at(".loading"));
            m_sweep = true;
        }
        m_part->going = m_now.loading->going = true;
        m_stop = false;
        m_wait = 0;
        if (!keepPart()) {
            m_part->going = m_now.loading->going = false;
            m_now.why = Why::NotWritten;
        }
        const auto& o = m_part->offer;
        say(o.version, m_now.why != Why::None ? "failed" : same ? "goes on" : "begun", m_now.why, part);
    }
    m_wake.notify_all();
    return true;
}

bool Maps::keepPart() {
    ::mkdir(at(".loading").c_str(), 0750);
    ::mkdir(at(".loading/map").c_str(), 0750);
    return put(at(".loading/part"), m_part->written());
}

// Out of sight at once; deleted by the thread, for it may be long.
bool Maps::away(const std::string& path) {
    const auto name = ".gone-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    return ::rename(path.c_str(), at(name.c_str()).c_str()) == 0;
}

bool Maps::stop() {
    {
        const std::lock_guard lock(m_mutex);
        if (!m_now.loading || !m_now.loading->going) return false;
        m_stop = true;
    }
    m_wake.notify_all();
    return true;
}

bool Maps::drop(const std::string& region, bool part) {
    {
        const std::lock_guard lock(m_mutex);
        if (!m_now.loading || m_now.loading->going || m_now.loading->region != region || m_now.loading->part != part) return false;
        const auto& o = m_part->offer;
        say(o.version, "removed, what had come of it", Why::None, part);
        m_part.reset();
        m_now.loading.reset();
        m_now.why = Why::None;
        away(at(".loading"));
        m_sweep = true;
    }
    m_wake.notify_all();
    return true;
}

bool Maps::remove(const MapHere& map) {
    if (map.disk) return false;
    {
        const std::lock_guard lock(m_mutex);
        if (!away(map.path)) return false;
        m_sweep = true;
        say(map.version, "removed");
        tidy();
    }
    if (chosen() == map.path) choose("");
    m_wake.notify_all();
    return true;
}

void Maps::run() {
    std::unique_lock lock(m_mutex);
    while (!m_ending) {
        if (m_sweep && m_now.folder) {
            m_sweep = false;
            lock.unlock();
            std::error_code bad;
            std::vector<std::string> all;
            for (const auto& one : fs::directory_iterator(m_places.own, bad))
                if (one.path().filename().string().rfind(".gone-", 0) == 0) all.push_back(one.path().string());
            for (const auto& one : all) gone(one);
            gone(at(".look"));
            lock.lock();
            continue;
        }
        if (m_look) {
            m_look = false;
            lookNow(lock);
            continue;
        }
        const bool going = m_now.loading && m_now.loading->going;
        if (going && m_stop) {
            finish(lock, Why::None, true);
            continue;
        }
        if (going && !m_wait) {
            loadNow(lock);
            continue;
        }
        const auto woken = [&] { return m_ending || m_look || (m_sweep && m_now.folder) || (m_now.loading && m_now.loading->going && (m_stop || !m_wait)); };
        if (!going) m_wake.wait(lock, woken);
        else if (!m_wake.wait_for(lock, std::chrono::milliseconds(m_wait), woken)) loadNow(lock);
    }
}

// THE CHANGE-OVER (ivx-hmi market/README.md), in this one place: once the station's depot has answered, the signed list counts for nothing. When every
// station has a depot, this goes with listNow, market(), follow() and a Part's address and hosts.
bool Maps::depot() const { return ::access(at(".depot.json").c_str(), F_OK) == 0; }

void Maps::lookNow(std::unique_lock<std::mutex>& lock) {
    const uint64_t had = m_now.index.depot ? 0 : m_now.index.number;
    lock.unlock();
    Index index;
    Why why = Why::NotReached;
    const auto said = m_depot.catalogue([this] { return m_ending.load(); });
    if (said.is == Depot::Is::None && !depot()) why = listNow(index, had);
    else if (said.is == Depot::Is::Good && catalogue(said.text, index)) {
        why = put(at(".depot.json"), said.text) ? Why::None : Why::NotWritten;
        if (why == Why::None) gone(at(".index.json"));
    }
    lock.lock();
    m_now.looking = false;
    m_now.why = why;
    if (why == Why::None) {
        if (!index.depot && today() > index.valid_until) m_now.why = Why::Ended;
        m_now.index = std::move(index);
    }
    lock.unlock();
    m_changed();
    lock.lock();
}

Maps::Why Maps::listNow(Index& index, uint64_t had) {
    const auto from = market(m_places.market);
    if (from.server.empty()) return Why::NoServer;
    const std::string work = at(".look"), file = work + "/maps.mender";
    gone(work);
    ::mkdir(work.c_str(), 0750), ::mkdir((work + "/files").c_str(), 0750);
    std::ofstream out(file, std::ios::binary);
    const auto got = follow(from.server + "/maps.mender", {}, 0, 4u << 20, from.ca, [this] { return m_ending.load(); },
                            [&](const char* data, size_t n, bool) { return bool(out.write(data, std::streamsize(n))); });
    out.close();
    Why why = Why::None;
    std::string list;
    if (got.is == Got::Ours || (got.is == Got::All && !out)) why = Why::NotWritten;
    else if (got.is != Got::All) why = got.is == Got::Cut ? Why::NotReached : got.is == Got::NotThere ? Why::NotThere : Why::Refused;
    else if (list = opened(file, m_places.trust, m_places.tool, work + "/files"); !parse(list, index) || index.number < had) why = Why::Refused;
    else if (!put(at(".index.json"), list)) why = Why::NotWritten;
    gone(work);
    return why;
}

// Of a map of the depot, before anything of it is loaded: does the small file that the fleet's key signed say the same of it? None: it does.
std::optional<Maps::Why> Maps::provenNow(Part& part, const std::function<bool()>& given_up) {
    const auto& o = part.offer;
    const auto link = m_depot.link(o.name_there(), o.version, o.signed_there() + ".mender", given_up);
    if (link.is != Depot::Is::Good) return link.is == Depot::Is::NotThere ? Why::NotThere : Why::NotReached;
    const std::string work = at(".look"), file = work + "/map.mender";
    gone(work);
    ::mkdir(work.c_str(), 0750), ::mkdir((work + "/files").c_str(), 0750);
    std::ofstream out(file, std::ios::binary);
    const auto got = get(link.text, 0, 4u << 20, "", given_up, [&](const char* data, size_t n, bool) { return bool(out.write(data, std::streamsize(n))); }, link.ca);
    out.close();
    Index its;
    std::optional<Why> why;
    if (got.is == Got::Ours || (got.is == Got::All && !out)) why = Why::NotWritten;
    else if (got.is != Got::All) why = got.is == Got::Broken ? Why::Refused : Why::NotReached;
    else if (!parse(opened(file, m_places.trust, m_places.tool, work + "/files", o.signed_there()), its, true) || !(o.part() ? its.searches : its.maps).size() ||
             !(o.part() ? its.searches : its.maps)[0].same(o)) why = Why::Refused;
    gone(work);
    part.proven = !why;
    return why;
}

// The loading is over for now. keep: what came stays, for "go on".
void Maps::finish(std::unique_lock<std::mutex>& lock, Why why, bool keep) {
    m_stop = false;
    m_wait = 0;
    m_now.why = why;
    const auto& o = m_part->offer;
    m_now.region = o.region, m_now.part = o.part();
    say(o.version, why != Why::None ? "failed" : keep ? "stopped" : "done", why, o.part());
    m_part->to.reset();
    if (keep) {
        m_part->going = m_now.loading->going = m_now.loading->checking = false;
        put(at(".loading/part"), m_part->written());
        std::istringstream mark(text(at(".loading/at")));
        uint64_t form = 0, had = 0;
        mark >> form >> had;
        m_now.loading->taken = had;
    } else {
        m_part.reset();
        m_now.loading.reset();
        gone(at(".loading"));
    }
    lock.unlock();
    m_changed();
    lock.lock();
}

void Maps::loadNow(std::unique_lock<std::mutex>& lock) {
    auto& part = *m_part;                             // nobody else touches it while it is going
    const auto& o = part.offer;
    const auto given_up = [this] { return m_ending || m_stop; };
    lock.unlock();
    const std::string folder = at(".loading/map");
    const auto anew = [&] { part.to = std::make_unique<Unpacker>(folder, o.unpacked), part.marked = 0; };
    const auto clean = [&] { gone(at(".loading/at")), gone(folder), ::mkdir(folder.c_str(), 0750), anew(); };
    if (!part.to) {
        anew();
        if (const auto mark = text(at(".loading/at")); mark.empty()) clean();
        else if (!part.to->resume(mark)) clean();
        else part.marked = part.to->taken();
    }
    auto& to = part.to;
    const auto over = [&](Why why, bool keep) { lock.lock(), finish(lock, why, keep); };
    const auto noRoom = [&](uint64_t more) {
        const uint64_t has = room(m_places.own), needs = more + m_places.free;
        if (has >= needs) return false;
        const std::lock_guard again(m_mutex);
        m_now.needs = needs, m_now.has = has;
        return true;
    };
    if (noRoom(o.unpacked - std::min(o.unpacked, to->unpacked()))) return over(Why::NoRoom, true);

    bool lack = false, long_ = false;
    const uint64_t began = to->taken();
    uint64_t looked = to->taken(), shown = to->taken() * 100 / o.size;
    const auto keep = [&] {
        if (const auto mark = to->mark(); !mark.empty() && put(at(".loading/at"), mark)) part.marked = to->taken();
    };
    Got got;
    got.is = Got::All;
    if (part.depot && !part.proven)
        if (const auto why = provenNow(part, given_up); why && !given_up()) {
            if (*why != Why::NotReached) return over(*why, *why != Why::Refused);
            got.is = Got::Cut;                        // and once more, as after a break
        }
    if (to->taken() < o.size && got.is == Got::All && !given_up()) {
        const auto take = [&](const char* data, size_t n, bool begin) {
            if (begin && to->taken()) {               // a server that knows no parts sends all of it again
                clean();
                looked = shown = 0;
            }
            if (!to->add(data, n)) return false;
            if (to->taken() > o.size) return long_ = true, false;
            if (to->taken() - looked >= 4u << 20) {
                looked = to->taken();
                if (noRoom(0)) return lack = true, false;
            }
            if (to->taken() - part.marked >= Mark) keep();
            if (const uint64_t is = to->taken() * 100 / o.size; is != shown) {
                shown = is;
                { const std::lock_guard again(m_mutex); m_now.loading->taken = to->taken(), m_now.why = Why::None; }
                m_changed();
            }
            return true;
        };
        if (!part.depot) got = follow(part.address, part.hosts, to->taken(), o.size, market(m_places.market).ca, given_up, take);
        else if (const auto link = m_depot.link(o.name_there(), o.version, o.file, given_up); link.is != Depot::Is::Good) got.is = link.is == Depot::Is::NotThere ? Got::NotThere : Got::Cut;
        else {
            got = get(link.text, to->taken(), o.size, "", given_up, take, link.ca);
            if (got.is == Got::NotThere || got.is == Got::Refused) got.is = Got::Cut;     // it is the link that is no good, it may have run out: the next one
        }
    }
    if (to->full() && !lack) {
        noRoom(o.unpacked - std::min(o.unpacked, to->unpacked()));
        lack = true;
    }
    if (given_up() || lack || (to->problem().empty() && got.is == Got::Cut)) keep();
    if (m_ending) { part.to.reset(); lock.lock(); return; }
    if (m_stop) return over(Why::None, true);
    if (lack) return over(Why::NoRoom, true);
    if (!to->problem().empty() || long_ || got.is == Got::Broken) return over(Why::Broken, false);
    if (got.is == Got::Cut || (got.is == Got::All && to->taken() < o.size)) {
        lock.lock();                                  // it goes on by itself: the person asked for it
        if (m_now.why != Why::NotReached) say(o.version, "waits and tries again", Why::NotReached, o.part());   // once, however often it is tried
        m_now.why = Why::NotReached, m_now.region = o.region, m_now.part = o.part();
        m_wait = std::min(m_wait && to->taken() == began ? m_wait * 2 : m_places.again, 60000);
        lock.unlock();
        m_changed();
        lock.lock();
        return;
    }
    if (got.is != Got::All) return over(got.is == Got::NotThere ? Why::NotThere : Why::Refused, true);

    // All of it is here. Nothing of it is used before it is seen to be what the signed list says.
    if (to->sum() != o.sha256 || !to->finished() || to->unpacked() != o.unpacked) return over(Why::Broken, false);
    { const std::lock_guard again(m_mutex); m_now.loading->checking = true, m_now.loading->taken = o.size, m_now.why = Why::None; }
    m_changed();
    keep();
    const std::string wrong = wrongIn(folder, given_up, o.part());
    if (m_ending) { part.to.reset(); lock.lock(); return; }
    if (m_stop) return over(Why::None, true);
    if (o.part()) {                                   // beside its map, in one step; until then, and where anything is wrong, the search is the one before
        std::istringstream line(text(folder + "/version")), fits(text(folder + "/fits"));
        std::string region, version;
        std::vector<std::string> all;
        line >> region >> version;
        for (std::string one; fits >> one;) all.push_back(one);
        if (!wrong.empty() || region != o.region || version != o.version || all != o.fits || !m_places.reads || !m_places.reads(folder)) return over(Why::Broken, false);
        const auto maps = here();
        if (std::none_of(maps.begin(), maps.end(), [&](const auto& map) { return SearchHere{region, version, "", all, 0}.fit(map); })) return over(Why::NoFit, false);
        const std::string place = at((".search-" + region + "-" + version).c_str());
        away(place);
        if (::rename(folder.c_str(), place.c_str()) || !down(m_places.own)) return over(Why::NotWritten, true);
        tidy();                                       // the one that it takes the place of
        lock.lock();
        m_sweep = true;
        return finish(lock, Why::None, false);
    }
    const auto is = mapIn(folder, false);
    if (!wrong.empty() || !is || is->region != o.region || is->version != o.version) return over(Why::Broken, false);
    const std::string place = at((o.region + "-" + o.version).c_str());
    away(place);   // of the same version, loaded anew
    if (::rename(folder.c_str(), place.c_str()) || !down(m_places.own)) return over(Why::NotWritten, true);
    const auto was = chosen();
    const auto before = was.empty() ? std::nullopt : mapIn(was, false);
    if (!before || (before->region == o.region && was.rfind(m_places.own + "/", 0) == 0)) choose(place);
    lock.lock();
    m_sweep = true;
    finish(lock, Why::None, false);
}

}  // namespace system_navigation
