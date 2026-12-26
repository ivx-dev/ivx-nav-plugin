#include "Search.hh"

#include <sqlite3.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string_view>

namespace system_navigation {
namespace {

constexpr size_t Most = 5;               // answers
constexpr int Looked = 60000;            // names that are weighed, at most
enum { City, Town, Village, Part, Small, Thing, Street };

struct Statement {
    sqlite3_stmt* s = nullptr;
    Statement(sqlite3* db, const char* sql) { sqlite3_prepare_v2(db, sql, -1, &s, nullptr); }
    ~Statement() { sqlite3_finalize(s); }
    Statement(const Statement&) = delete;
    void bind(int i, const std::string& v) { sqlite3_bind_text(s, i, v.data(), int(v.size()), SQLITE_TRANSIENT); }
    void bind(int i, int64_t v) { sqlite3_bind_int64(s, i, v); }
    bool step() { return s && sqlite3_step(s) == SQLITE_ROW; }
    int64_t number(int i) { return sqlite3_column_int64(s, i); }
    std::string text(int i) { const auto* t = sqlite3_column_text(s, i); return t ? reinterpret_cast<const char*>(t) : ""; }
};

std::vector<std::string> split(const std::string& folded) {
    std::vector<std::string> out(1);
    for (const unsigned char c : folded) {
        if (std::isalnum(c) || c >= 0x80) out.back() += char(c);
        else if (!out.back().empty()) out.emplace_back();
    }
    if (out.back().empty()) out.pop_back();
    return out;
}
std::string join(const std::vector<std::string>& w, size_t from, size_t to) {
    std::string out;
    for (size_t i = from; i < to; ++i) out += (out.empty() ? "" : " ") + w[i];
    return out;
}
// What a street's name begins with, folded, and nobody says who looks for it.
bool wayKind(const std::string& word) {
    static const std::set<std::string> kinds{"strada", "bulevardul", "calea", "soseaua", "aleea", "splaiul", "piata", "drumul", "intrarea", "prelungirea"};
    return kinds.count(word) > 0;
}
bool starts(const std::string& word, const std::string& with) { return word.compare(0, with.size(), with) == 0; }

template <size_t N> void put(char (&to)[N], std::string_view from) {
    size_t n = std::min(from.size(), N - 1);
    if (n < from.size()) while (n && (static_cast<unsigned char>(from[n]) & 0xC0) == 0x80) --n;
    to[from.copy(to, n)] = '\0';
}

struct Hit { int64_t id = 0, kind = 0, cls = 0, town = 0; std::string name; Point at; double cost = 0; };

class Bundle : public Search {
public:
    explicit Bundle(std::string maps) : m_file(maps + "/search.sqlite") {}
    ~Bundle() override { sqlite3_close(m_db); }

    std::vector<system_navigation_NavPlace> find(const Wanted& wanted, const std::function<bool()>& given_up) override {
        const auto words = split(fold(wanted.words));
        if (words.empty() || !open()) return {};
        sqlite3_progress_handler(m_db, 2000, [](void* p) { return int((*static_cast<const std::function<bool()>*>(p))()); }, const_cast<std::function<bool()>*>(&given_up));
        auto hits = named(words, wanted.near);
        std::vector<Hit> all;
        // A kind of place, alone or with a town: "tankstelle", "tankstelle ulm". A town of that very name goes first.
        if (const auto [kind, rest] = kindOf(words); kind) {
            auto near = wanted.near;
            if (!rest.empty()) {
                near.reset();
                for (const auto& h : named(rest, wanted.near)) if (h.cls <= Small) { near = h.at; break; }
            }
            if (near) {
                if (!hits.empty() && hits[0].cls <= Village && fold(hits[0].name) == join(words, 0, words.size())) all.push_back(hits[0]);
                for (auto& h : nearest(kind, *near)) all.push_back(std::move(h));
            }
        }
        if (all.empty() && hits.empty())
            if (const auto right = corrected(words); right != words) hits = named(right, wanted.near);
        for (auto& h : hits)
            if (std::none_of(all.begin(), all.end(), [&](const Hit& a) { return a.id == h.id; })) all.push_back(std::move(h));
        if (all.size() > Most) all.resize(Most);
        std::vector<system_navigation_NavPlace> out;
        for (const auto& h : all) {
            system_navigation_NavPlace p{};
            const std::string label = h.kind ? one("select label from kind where id=?", h.kind) : "";
            const std::string town = h.town ? one("select name from p where id=?", h.town) : "";
            put(p.id, "p" + std::to_string(h.id));
            put(p.name, h.name.empty() ? label : h.name);
            put(p.where, label.empty() || h.name.empty() ? town : town.empty() ? label : label + " · " + town);
            p.latitude = h.at.latitude, p.longitude = h.at.longitude;
            out.push_back(p);
        }
        sqlite3_progress_handler(m_db, 0, nullptr, nullptr);
        return out;
    }

private:
    bool open() {
        if (!m_db && sqlite3_open_v2(("file:" + m_file + "?immutable=1").c_str(), &m_db, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI | SQLITE_OPEN_NOMUTEX, nullptr) != SQLITE_OK) {
            sqlite3_close(m_db);
            m_db = nullptr;
        }
        return m_db;
    }
    std::string one(const char* sql, int64_t id) {
        Statement s(m_db, sql);
        s.bind(1, id);
        return s.step() ? s.text(0) : "";
    }
    static Hit hit(Statement& s) { return {s.number(0), s.number(2), s.number(3), s.number(6), s.text(1), {double(s.number(4)) / 1e5, double(s.number(5)) / 1e5}}; }

    // What has all the words, each as a word's beginning; the best first. A place counts by its size, by how near it is
    // (twice as far is one more), and by how much of its name was typed.
    std::vector<Hit> named(const std::vector<std::string>& words, const std::optional<Point>& near) {
        std::string match;
        for (const auto& w : words) match += "\"" + w + "\"* ";
        Statement s(m_db, "select p.id, p.name, p.kind, p.class, p.lat, p.lon, p.town from names join p on p.id=names.rowid where names match ? limit ?");
        s.bind(1, match);
        s.bind(2, Looked);
        const std::string whole = join(words, 0, words.size());
        std::vector<Hit> best;
        while (s.step()) {
            Hit h = hit(s);
            constexpr double Size[] = {-5, 0, 2.5, 4, 4.5, 4, 4.5};
            h.cost = Size[std::clamp<int64_t>(h.cls, 0, 6)] + (near ? std::log2(1 + length(*near, h.at) / 2000) : 0);
            const auto of = split(fold(h.name));
            // "Calea Victoriei" is Victoriei to whoever looks for it. The whole name is worth much of a town, which is looked for from
            // afar; of a street, a shop or a stop with the same word the near one is meant.
            const std::string name = join(of, of.size() > 1 && wayKind(of[0]) && !wayKind(words[0]) ? 1 : 0, of.size());
            if (name == whole) h.cost -= h.cls <= Town ? 6 : h.cls == Village ? 5 : h.cls == Small ? 4 : 3;
            else {
                size_t there = 0;
                for (const auto& w : words) there += std::any_of(of.begin(), of.end(), [&](const auto& o) { return starts(o, w); });
                h.cost += starts(name, whole) ? -1.5 : there == words.size() ? 0 : there ? 1.5 : 5;     // by its town or in another language
                h.cost += std::min(1.5, 0.3 * double(of.size() > there ? of.size() - there : 0));
            }
            const auto before = [](const Hit& a, const Hit& b) { return a.cost != b.cost ? a.cost < b.cost : a.id < b.id; };
            if (best.size() == Most * 2 && !before(h, best.back())) continue;
            // The same name in the same place is one: a station and its platforms; and so are a street's parts in one town.
            const auto same = [&](const Hit& a) { return a.name == h.name && (length(a.at, h.at) < 500 || (!a.kind && !h.kind && a.town && a.town == h.town)); };
            const auto at = std::upper_bound(best.begin(), best.end(), h, before);
            if (std::any_of(best.begin(), at, same)) continue;
            best.erase(std::remove_if(at, best.end(), same), best.end());
            best.insert(std::upper_bound(best.begin(), best.end(), h, before), std::move(h));
            if (best.size() > Most * 2) best.pop_back();
        }
        return best;
    }

    int64_t kind(const std::string& words) {
        Statement exact(m_db, "select kind from kind_word where word=?");
        exact.bind(1, words);
        if (exact.step()) return exact.number(0);
        if (words.size() < 4) return 0;
        Statement begun(m_db, "select min(kind), max(kind) from kind_word where word>=?1 and word<?1||'{'");       // while it is typed
        begun.bind(1, words);
        return begun.step() && begun.number(0) == begun.number(1) ? begun.number(0) : 0;
    }
    std::pair<int64_t, std::vector<std::string>> kindOf(const std::vector<std::string>& words) {
        if (const auto k = kind(join(words, 0, words.size()))) return {k, {}};
        for (size_t i = words.size() - 1; i > 0; --i) {
            Statement exact(m_db, "select kind from kind_word where word=?");
            exact.bind(1, join(words, 0, i));
            if (exact.step()) return {exact.number(0), {words.begin() + long(i), words.end()}};
        }
        return {0, {}};
    }

    // In rings of cells, a tenth of a degree each, until nothing nearer can come.
    std::vector<Hit> nearest(int64_t kind, Point near) {
        const int64_t row = int64_t(std::floor(near.latitude * 10)) + 900, column = int64_t(std::floor(near.longitude * 10)) + 1800;
        const double side = 11132 * std::cos(near.latitude * M_PI / 180);
        Statement s(m_db, "select id, name, kind, class, lat, lon, town from p where kind=?1 and cell between ?2 and ?3");
        std::vector<Hit> all;
        const auto look = [&](int64_t r, int64_t from, int64_t to) {
            sqlite3_reset(s.s);
            s.bind(1, kind), s.bind(2, r * 3600 + from), s.bind(3, r * 3600 + to);
            while (s.step()) {
                Hit h = hit(s);
                h.cost = length(near, h.at);
                all.push_back(std::move(h));
            }
        };
        for (int64_t ring = 0; ring < 20; ++ring) {
            for (int64_t r = row - ring; r <= row + ring; ++r) {
                if (r == row - ring || r == row + ring) look(r, column - ring, column + ring);
                else look(r, column - ring, column - ring), look(r, column + ring, column + ring);
            }
            std::sort(all.begin(), all.end(), [](const Hit& a, const Hit& b) { return a.cost < b.cost; });
            if (all.size() >= Most && all[Most - 1].cost <= double(ring) * side) break;
        }
        if (all.size() > Most) all.resize(Most);
        return all;
    }

    // Each word that begins no name, by the word nearest to it; of several the one that is in more names.
    std::vector<std::string> corrected(std::vector<std::string> words) {
        for (auto& w : words) {
            Statement known(m_db, "select 1 from names where names match ? limit 1");
            known.bind(1, "\"" + w + "\"*");
            if (known.step() || w.size() < 4) continue;
            std::string match;
            for (size_t i = 0; i + 3 <= w.size(); ++i) match += (match.empty() ? "\"" : " OR \"") + w.substr(i, 3) + "\"";
            Statement s(m_db, "select words.word, words.n from letters join words on words.id=letters.rowid where letters match ?");
            s.bind(1, match);
            double best = w.size() < 5 ? 1.5 : 2.5;
            std::string right = w;
            while (s.step()) {
                const std::string word = s.text(0);
                if (word.size() + 2 < w.size()) continue;
                const double d = slips(w, word) - 0.02 * std::log2(1 + double(s.number(1)));
                if (d < best) best = d, right = word;
            }
            w = right;
        }
        return words;
    }

    const std::string m_file;
    sqlite3* m_db = nullptr;
};

}  // namespace

// Latin letters alone: of others SQLite's own folding takes care, in the names and in what is asked.
std::string fold(const std::string& text) {
    static const std::map<uint32_t, const char*> plain = [] {
        std::map<uint32_t, const char*> m;
        const auto add = [&](const char* to, std::initializer_list<uint32_t> from) { for (const auto c : from) m[c] = to; };
        add("a", {0xC0, 0xC1, 0xC2, 0xC3, 0xC4, 0xC5, 0xE0, 0xE1, 0xE2, 0xE3, 0xE4, 0xE5, 0x100, 0x101, 0x102, 0x103, 0x104, 0x105, 0x1CD, 0x1CE});
        add("c", {0xC7, 0xE7, 0x106, 0x107, 0x108, 0x109, 0x10A, 0x10B, 0x10C, 0x10D});
        add("d", {0x10E, 0x10F, 0x110, 0x111});
        add("e", {0xC8, 0xC9, 0xCA, 0xCB, 0xE8, 0xE9, 0xEA, 0xEB, 0x112, 0x113, 0x114, 0x115, 0x116, 0x117, 0x118, 0x119, 0x11A, 0x11B});
        add("g", {0x11C, 0x11D, 0x11E, 0x11F, 0x120, 0x121, 0x122, 0x123});
        add("i", {0xCC, 0xCD, 0xCE, 0xCF, 0xEC, 0xED, 0xEE, 0xEF, 0x128, 0x129, 0x12A, 0x12B, 0x12E, 0x12F, 0x130});
        add("l", {0x139, 0x13A, 0x13B, 0x13C, 0x13D, 0x13E, 0x141, 0x142});
        add("n", {0xD1, 0xF1, 0x143, 0x144, 0x145, 0x146, 0x147, 0x148});
        add("o", {0xD2, 0xD3, 0xD4, 0xD5, 0xD6, 0xD8, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF8, 0x14C, 0x14D, 0x150, 0x151});
        add("r", {0x154, 0x155, 0x158, 0x159});
        add("s", {0x15A, 0x15B, 0x15C, 0x15D, 0x15E, 0x15F, 0x160, 0x161, 0x218, 0x219});
        add("t", {0x162, 0x163, 0x164, 0x165, 0x21A, 0x21B});
        add("u", {0xD9, 0xDA, 0xDB, 0xDC, 0xF9, 0xFA, 0xFB, 0xFC, 0x168, 0x169, 0x16A, 0x16B, 0x16E, 0x16F, 0x170, 0x171, 0x172, 0x173});
        add("y", {0xDD, 0xFD, 0xFF, 0x178});
        add("z", {0x179, 0x17A, 0x17B, 0x17C, 0x17D, 0x17E});
        add("ss", {0xDF, 0x1E9E});
        add("ae", {0xC6, 0xE6});
        for (uint32_t c = 0x300; c < 0x370; ++c) m[c] = "";           // an accent of its own
        return m;
    }();
    std::string out;
    for (size_t i = 0; i < text.size();) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        const size_t n = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
        uint32_t letter = n == 1 ? c : c & (0xFF >> (n + 1));
        for (size_t k = 1; k < n && i + k < text.size(); ++k) letter = letter << 6 | (static_cast<unsigned char>(text[i + k]) & 0x3F);
        if (n == 1) out += char(std::tolower(c));
        else if (const auto p = plain.find(letter); p != plain.end()) out += p->second;
        else out += text.substr(i, n);
        i += n;
    }
    return out;
}

double slips(const std::string& a, const std::string& b) {            // Damerau and Levenshtein's, two neighbours swapped being one
    std::vector<std::vector<int>> d(a.size() + 1, std::vector<int>(b.size() + 1));
    for (size_t i = 0; i <= a.size(); ++i) d[i][0] = int(i);
    for (size_t j = 0; j <= b.size(); ++j) d[0][j] = int(j);
    for (size_t i = 1; i <= a.size(); ++i)
        for (size_t j = 1; j <= b.size(); ++j) {
            d[i][j] = std::min({d[i - 1][j] + 1, d[i][j - 1] + 1, d[i - 1][j - 1] + (a[i - 1] != b[j - 1])});
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) d[i][j] = std::min(d[i][j], d[i - 2][j - 2] + 1);
        }
    const int begun = *std::min_element(d[a.size()].begin(), d[a.size()].end());
    return begun + std::min(0.9, 0.3 * (d[a.size()][b.size()] - begun));
}

std::unique_ptr<Search> bundleSearch(const std::string& maps) { return std::make_unique<Bundle>(maps); }

}  // namespace system_navigation
