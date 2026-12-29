#include "impl/Where.hh"

#include "impl/Bundle.hh"

#include <array>

namespace system_navigation {
namespace {

using Words = std::vector<std::string>;
using Is = Where::Is;
constexpr double Clear = 1.5;            // the best is this much better than the next, in the costs below: then it is meant
constexpr double Never = 1e9;

bool digits(const std::string& w) { return !w.empty() && w[0] >= '0' && w[0] <= '9'; }
bool any(const std::string& w, const std::set<std::string>& of) { return of.count(w) > 0; }
Words part(const Words& w, size_t from, size_t to) { return {w.begin() + long(from), w.begin() + long(to)}; }

// A street's words as the index has them: its kind in Romanian where it is said so or shortened, and none where it is said in another language
// ("Victoriei Street"), for that does not say which.
Words streetWords(const Words& said) {
    static const std::map<std::string, std::string> kinds{
        {"str", "strada"}, {"strazii", "strada"}, {"ulita", "strada"}, {"bd", "bulevardul"}, {"bld", "bulevardul"}, {"blvd", "bulevardul"}, {"bdul", "bulevardul"},
        {"bulevard", "bulevardul"}, {"boulevard", "bulevardul"}, {"cal", "calea"}, {"al", "aleea"}, {"alee", "aleea"}, {"sos", "soseaua"}, {"sosea", "soseaua"},
        {"spl", "splaiul"}, {"splai", "splaiul"}, {"pta", "piata"}, {"square", "piata"}, {"platz", "piata"}, {"intr", "intrarea"}, {"drum", "drumul"},
        {"street", ""}, {"road", ""}, {"avenue", ""}, {"strasse", ""}, {"улица", ""}, {"площадь", "piata"}, {"бульвар", "bulevardul"}, {"in", ""}, {"din", ""}, {"im", ""}, {"the", ""}};
    Words out;
    std::string kind;
    for (size_t i = 0; i < said.size(); ++i) {
        const auto at = kinds.find(said[i]);
        const std::string word = at == kinds.end() ? said[i] : at->second;
        if (at != kinds.end() && wayKind(word) && i + 1 == said.size() && !out.empty()) kind = word;       // "Unirii square"
        else if (!word.empty()) out.push_back(word);
    }
    if (!kind.empty()) out.insert(out.begin(), kind);
    return out;
}
Words bare(const Words& street) { return street.size() > 1 && wayKind(street[0]) ? part(street, 1, street.size()) : street; }

// Letters that sound alike become one, by the nearest of the languages that such names are said in.
std::string soundOf(const std::string& folded) {
    static const std::vector<std::pair<std::string, std::string>> alike{
        {"tsch", "c"}, {"sch", "s"}, {"tch", "c"}, {"tz", "t"}, {"ts", "t"}, {"sh", "s"}, {"zh", "j"}, {"ch", "c"}, {"gh", "g"}, {"ph", "f"}, {"th", "t"}, {"ck", "c"}, {"qu", "cu"},
        {"oo", "u"}, {"ee", "i"}, {"ou", "u"}, {"k", "c"}, {"q", "c"}, {"w", "v"}, {"y", "i"}, {"x", "cs"},
        {"а", "a"}, {"б", "b"}, {"в", "v"}, {"г", "g"}, {"д", "d"}, {"е", "e"}, {"ё", "o"}, {"ж", "j"}, {"з", "z"}, {"и", "i"}, {"й", "i"}, {"к", "c"}, {"л", "l"}, {"м", "m"},
        {"н", "n"}, {"о", "o"}, {"п", "p"}, {"р", "r"}, {"с", "s"}, {"т", "t"}, {"у", "u"}, {"ф", "f"}, {"х", "h"}, {"ц", "t"}, {"ч", "c"}, {"ш", "s"}, {"щ", "s"}, {"ъ", ""},
        {"ы", "i"}, {"ь", ""}, {"э", "e"}, {"ю", "iu"}, {"я", "ia"}};
    std::string out;
    for (size_t i = 0; i < folded.size();) {
        if (folded[i] == '\xd0' && i + 1 < folded.size() && folded[i + 1] >= '\x90' && folded[i + 1] <= '\xaf') {        // А to Я: fold() knows Latin letters alone
            const auto low = static_cast<unsigned char>(folded[i + 1]);
            out += soundOf(low < 0xA0 ? std::string{'\xd0', char(low + 0x20)} : std::string{'\xd1', char(low - 0x20)});
            i += 2;
            continue;
        }
        const auto at = std::find_if(alike.begin(), alike.end(), [&](const auto& a) { return folded.compare(i, a.first.size(), a.first) == 0; });
        const std::string to = at == alike.end() ? folded.substr(i, 1) : at->second;
        i += at == alike.end() ? 1 : at->first.size();
        for (const char c : to) if (c != ' ' && (out.empty() || out.back() != c)) out += c;
    }
    return out;
}
bool vowel(char c) { return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u'; }
double other(char a, char b) {
    if (a == b) return 0;
    if (vowel(a) && vowel(b)) return 0.5;
    static const std::set<std::pair<char, char>> like{{'b', 'p'}, {'d', 't'}, {'c', 'g'}, {'f', 'v'}, {'s', 'z'}, {'j', 's'}, {'c', 's'}, {'c', 'h'}, {'g', 'j'}, {'m', 'n'}, {'i', 'j'}};
    return like.count(std::minmax(a, b)) ? 0.5 : 1;
}

struct Settlement { int64_t id, cls, parent; std::string name, words, heard, first; Point at; };
struct Settled {                                                     // of one name in one place, though the map may have it more than once: its point, its outline
    std::string name;
    int64_t cls = 0, parent = 0;
    Point at;
    std::set<int64_t> ids;
    double cost = 0;
    bool exact = false;                                              // it is called just so, here or in another language
    double slips = 0;                                                // more than 0: it only sounds so
};
struct House { uint64_t number; std::string rest; Point at; };
using Several = std::vector<Settled>;

class Decider : public Finder, Bundle {
public:
    explicit Decider(const std::string& maps) : Bundle(maps) {}

    Where where(const Whither& wish, const std::function<bool()>& given_up) override {
        if (!open()) return {};
        sqlite3_progress_handler(m_db, 2000, [](void* p) { return int((*static_cast<const std::function<bool()>*>(p))()); }, const_cast<std::function<bool()>*>(&given_up));
        m_wish = &wish;
        Where w = decide();
        for (auto& t : w.found)
            if (wish.here) t.away = length(*wish.here, {t.place.latitude, t.place.longitude});
        if (w.is == Is::Clear && !w.town.empty() && !w.found[0].settlement) tellTown(w.found[0]);
        sqlite3_progress_handler(m_db, 0, nullptr, nullptr);
        return w;
    }

private:
    // In a town that was said, and another has its name: which one it is, so that a wrong one is heard. Not of the town that the car is in, and not of a
    // large one with a small namesake, unless the map has not the house there: then it may be the other's.
    void tellTown(Target& t) {
        const std::string id = one("select town from p where id=?", std::atoll(t.place.id + 1));
        const Settled town = around(std::atoll(id.c_str()));
        if (town.ids.empty() || mine().ids.count(*town.ids.begin())) return;
        const bool unsure = t.house == Target::House::Street || t.house == Target::House::Other || town.cls >= Village;
        const auto& all = settlements();
        if (std::none_of(all.begin(), all.end(), [&](const auto& o) { return o.name == town.name && o.cls <= Village && !town.ids.count(o.id) && (unsure || o.cls <= town.cls); })) return;
        const std::string near = town.parent ? one("select name from p where id=?", town.parent) : "", away = m_wish->here ? distance(length(*m_wish->here, town.at)) + " from here" : "";
        if (near.empty() && away.empty()) return;
        t.namesake = "There is another " + town.name + "; this one is " + (near.empty() || near == town.name ? "" : "near " + near + (away.empty() ? "" : ", ")) + away + ".";
    }

    Where decide() {
        const Words place = split(fold(m_wish->place));
        Words street = streetWords(split(fold(m_wish->street))), town = split(fold(m_wish->town));
        std::erase_if(town, [](const auto& w) { return any(w, {"in", "din", "orasul", "city", "town", "comuna", "satul"}); });
        const std::string number = house(fold(m_wish->number));
        if (!street.empty() && town.empty() && !place.empty() && place != street && clear(towns(place))) town = place;      // the town in the wrong field
        const Words& all = street.empty() ? place : street;
        const Words as = streetWords(all);
        if (!as.empty() && (!street.empty() || !number.empty() || std::any_of(as.begin(), as.end(), [](const auto& w) { return wayKind(w) || digits(w); }))) {
            const auto w = address(as, number, town);
            if (!street.empty() || wayKind(as[0]) || (w.is != Is::NotThere && w.is != Is::NoTown)) return w;
        }
        if (place.empty()) return town.empty() ? Where{} : settlement(town, number);
        if (!town.empty() && place == town) return settlement(town, number);
        return thing(place, town, number);
    }

    // A number as the index has it: "nr. 12 A" is 12a, "23/A" 23a, "7/2" 7/2, and of "86-90" the first.
    static std::string house(const std::string& said) {
        const auto parts = split(said);
        std::string out;
        for (const auto& p : parts) {
            if (out.empty() && !digits(p)) {
                if (parts.size() == 1) for (size_t i = 0; i < p.size(); ++i) if (digits(p.substr(i, 1))) return p.substr(i);     // "nr12"
                continue;
            }
            if (out.empty()) out = p;
            else return digits(p) ? said.find('/') != said.npos ? out + "/" + p : out : p.size() <= 3 ? out + p : out;
        }
        return out;
    }

    // ---- Settlements.

    const std::vector<Settlement>& settlements() {                   // the index has them first, by their size
        if (m_settlements.empty()) {
            Statement s(m_db, "select id, name, class, lat, lon, town from p order by id");
            while (s.step() && s.number(2) <= Small) {
                const auto w = split(fold(s.text(1)));
                const auto words = join(w, 0, w.size());
                m_settlements.push_back({s.number(0), s.number(2), s.number(5), s.text(1), words, sound(words), w.size() > 1 && s.number(2) <= Town ? sound(w[0]) : "", {double(s.number(3)) / 1e5, double(s.number(4)) / 1e5}});
            }
        }
        return m_settlements;
    }
    static double reach(int64_t cls) { return cls == City ? 12000 : cls == Town ? 6000 : 3000; }

    // The settlements of these words, the best first: by the whole name before its beginning ("Cluj") and before another language's, by size, and by how near;
    // where there is none of all that, by how it sounds.
    Several towns(const Words& words, bool heard = false) {
        if (words.empty()) return {};
        const std::string said = join(words, 0, words.size());
        Several out;
        const auto add = [&](const Settlement& s, double cost, bool exact, double slips = 0) {
            constexpr double Size[] = {0, 1.5, 4, 5, 6};
            cost += 3 * slips + Size[s.cls] + (m_wish->here ? 0.7 * std::log2(1 + length(*m_wish->here, s.at) / 5000) : 0);
            out.push_back({s.name, s.cls, s.parent, s.at, {s.id}, cost, exact, slips});
        };
        std::set<int64_t> foreign;
        std::string match;
        for (const auto& w : words) match += "\"" + w + "\" ";
        Statement in(m_db, "select names.rowid from names join p on p.id=names.rowid where names match ? and p.class<=2 limit 2000");
        in.bind(1, match);
        while (in.step()) foreign.insert(in.number(0));
        for (const auto& s : settlements()) {
            if (s.words == said) add(s, 0, true);
            else if (starts(s.words, said + " ")) add(s, s.cls == City ? 1 : 2, false);
            else if (!foreign.count(s.id) || foreign.count(s.parent)) continue;
            else if (!within(words, s.words)) add(s, 1, true);       // its name in another language
            else if (s.cls <= Town) add(s, 2, false);                // "Severin"
        }
        if (out.empty() && heard && said.size() >= 4) {
            const std::string as = sound(said);
            const auto near = [&](const std::string& name) {
                const double d = name.empty() ? Never : misheard(as, name);
                return d <= std::min(2.0, 0.26 * double(std::max(as.size(), name.size()))) ? std::max(d, 0.1) : Never;
            };
            for (const auto& s : settlements()) {
                if (const double d = near(s.heard); d < Never) add(s, 1, false, d);
                else if (const double first = near(s.first); first < Never) add(s, 2, false, first);         // "Kluj"
            }
        }
        std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.cost < b.cost; });
        Several one;                                                 // each once
        for (auto& s : out) {
            const auto same = std::find_if(one.begin(), one.end(), [&](const auto& o) { return o.name == s.name && length(o.at, s.at) < 1.5 * reach(std::min(o.cls, s.cls)); });
            if (same == one.end()) one.push_back(std::move(s));
            else same->ids.insert(s.ids.begin(), s.ids.end()), same->cls = std::min(same->cls, s.cls);
        }
        if (one.size() > 8) one.resize(8);
        return one;
    }
    // Every settlement of a name in that place, by the town that a street or a thing is said to be in.
    Settled around(int64_t id) {
        for (const auto& s : settlements()) {
            if (s.id != id) continue;
            Settled t{s.name, s.cls, s.parent, s.at, {s.id}, 0, true, 0};
            for (const auto& o : settlements())
                if (o.name == s.name && length(o.at, s.at) < 1.5 * reach(std::min(o.cls, s.cls))) t.ids.insert(o.id);
            return t;
        }
        return {};
    }
    static bool within(const Words& words, const std::string& name) {
        const auto of = split(name);
        return std::all_of(words.begin(), words.end(), [&](const auto& w) { return std::any_of(of.begin(), of.end(), [&](const auto& o) { return o == w; }); });
    }
    // One is meant: it is far before the next, no other is called just so while it is not, and what only sounds so sounds very much so.
    static bool clear(const Several& t) {
        constexpr double Heard[] = {2, 1.5, 0.5, 0.5, 0.5};
        if (t.empty() || t[0].slips > Heard[t[0].cls] || (t.size() > 1 && t[1].cost - t[0].cost < Clear)) return false;
        return t[0].exact || std::none_of(t.begin(), t.end(), [](const auto& o) { return o.exact; });
    }
    static bool in(const Settled& t, const Hit& h) { return t.ids.count(h.town) || t.ids.count(h.id); }
    static bool by(const Settled& t, const Hit& h) { return in(t, h) || length(t.at, h.at) < reach(t.cls) / 2; }        // where one town goes over into the next
    // The town that the car is in, as maps/search.py says it of a street: the nearest, a city reaching further than a village.
    const Settled& mine() {
        const Point at = m_wish->here.value_or(Point{});
        if (!m_mine.name.empty() && length(at, m_mineAt) < 200) return m_mine;
        m_mine = {}, m_mineAt = at;
        if (!m_wish->here) return m_mine;
        constexpr double Reach[] = {6, 2.5, 1};
        const Settlement* found = nullptr;
        double best = 25000;                                         // of a village; a city's, six times as far
        for (const auto& s : settlements())
            if (s.cls <= Village)
                if (const double d = length(at, s.at) / Reach[s.cls]; d < best && d * Reach[s.cls] < 25000) best = d, found = &s;
        return found ? m_mine = around(found->id) : m_mine;
    }

    Where settlement(const Words& words, const std::string& number, bool heard = true) {
        Where w;
        w.town = m_wish->town.empty() ? m_wish->place : m_wish->town;
        const auto all = towns(words, heard);
        if (all.empty()) return w.is = Is::NoTown, w;
        if (clear(all)) {
            w.is = Is::Clear, w.found = {meant(all)};
            if (!number.empty()) house(w, {all[0].ids.begin(), all[0].ids.end()}, number);
            return w;
        }
        w.is = Is::Which;
        for (const auto& t : all) if (w.found.size() < 3 && (t.exact || t.cost < all[0].cost + 2 * Clear)) w.found.push_back(target(t));
        return w;
    }

    // ---- Streets.

    using Hits = std::vector<Hit>;
    static Words name(const Hit& h) { return streetWords(split(fold(h.name))); }

    // The streets of these words that `allowed` lets by, one of each name in each town. Of the whole name, else of its kind alone another ("Calea" and not
    // "Strada"), else with all the words in it; and by how it sounds, where `in` says which town.
    Hits streets(const Words& words, const std::function<bool(const Hit&)>& allowed, const Settled* town) {
        Hits exact, like, partly;
        const Words short_ = bare(words);
        std::string match;
        for (const auto& w : short_) match += "\"" + w + "\"* ";
        Statement s(m_db, "select p.id, p.name, p.kind, p.class, p.lat, p.lon, p.town from names join p on p.id=names.rowid where names match ? and p.class=6");
        s.bind(1, match);
        while (s.step()) {
            Hit h = hit(s);
            const Words n = name(h);
            const bool whole = bare(n) == short_;
            if (!whole && !within(short_, join(n, 0, n.size()))) continue;       // of its town's name alone
            if (allowed(h)) (n == words || (whole && !wayKind(words[0])) ? exact : whole ? like : partly).push_back(std::move(h));
        }
        Hits out = !exact.empty() ? exact : !like.empty() ? like : partly;
        m_doubt = exact.empty() && like.empty() && std::all_of(partly.begin(), partly.end(), [&](const Hit& h) {
            const Words n = name(h);                                 // "Aleea Unirii de Jos" for "Strada Unirii"; "Eminescu" is Strada Mihai Eminescu
            return (wayKind(words[0]) && n[0] != words[0]) || bare(n).size() > short_.size() + 1;
        });
        if (out.empty() && town) {
            const std::string as = sound(join(short_, 0, short_.size()));
            double best = std::min(2.5, 0.3 * double(as.size()));
            std::string ids;
            for (const auto id : town->ids) ids += (ids.empty() ? "" : ",") + std::to_string(id);
            Statement all(m_db, ("select id, name, kind, class, lat, lon, town from p where class=6 and town in (" + ids + ")").c_str());
            while (all.step()) {
                Hit h = hit(all);
                const Words n = bare(name(h));
                const double d = misheard(as, sound(join(n, 0, n.size())));
                if (d > best) continue;
                if (d < best) out.clear();
                best = d;
                out.push_back(std::move(h));
            }
            m_doubt = best > double(as.size()) / 8 || std::all_of(out.begin(), out.end(), [&](const Hit& h) {      // "Victoria" is Victoriei; of "Tufenilor" it is asked whether Nuferilor is meant
                const Words full = name(h), n = bare(full);
                if (wayKind(words[0]) && full[0] != words[0]) return true;
                for (size_t i = 0; n.size() == short_.size() && i < n.size(); ++i)       // each word by itself: "Nicolae Cânea" is not Nicolae Galea
                    if (const std::string one = sound(short_[i]); misheard(one, sound(n[i])) > std::max(0.5, double(one.size()) / 8)) return true;
                return false;
            });
        }
        if (m_wish->here) for (auto& h : out) h.cost = length(*m_wish->here, h.at);
        std::stable_sort(out.begin(), out.end(), [](const Hit& a, const Hit& b) { return a.cost < b.cost; });
        return out;
    }
    struct Way { Hit at; Settled town; std::vector<int64_t> ids; };
    std::vector<Way> grouped(const Hits& hits, size_t most) {
        std::vector<Way> out;
        for (const auto& h : hits) {
            const auto same = std::find_if(out.begin(), out.end(), [&](const Way& s) { return s.at.name == h.name && (s.town.ids.count(h.town) || length(s.at.at, h.at) < 300); });
            if (same != out.end()) same->ids.push_back(h.id);
            else if (out.size() < most) out.push_back({h, around(h.town), {h.id}});
        }
        return out;
    }

    // Everything of an address that was said, whatever is in it: "strada victoriei 14 turda", "turda, victoriei 14".
    Where address(const Words& said, const std::string& number, const Words& town) {
        // A name may have a number of its own (Strada 1 Decembrie 1918): the longest name that there is comes first.
        std::vector<std::pair<Words, std::string>> readings;
        if (number.empty() || (said.size() > 1 && said.back() == number)) {
            for (size_t i = said.size(); i-- > 0;) {
                if (!digits(said[i]) || said.size() == 1) continue;
                Words left = said;
                const std::string n = left[i];
                left.erase(left.begin() + long(i));
                if (i < left.size() && left[i].size() == 1 && !digits(left[i])) {        // "14 a"
                    readings.push_back({left, n});
                    left.erase(left.begin() + long(i));
                    readings.back() = {left, n + said[i + 1]};
                }
                if (i > 0 && any(left[i - 1], {"nr", "no", "number", "numarul", "numero", "nummer", "numar"})) {
                    left.erase(left.begin() + long(i) - 1);
                    if (!left.empty()) { readings.clear(); readings.push_back({left, n}); break; }
                }
                if (std::any_of(left.begin(), left.end(), [](const auto& w) { return !wayKind(w); })) readings.push_back({left, n});
            }
            readings.insert(readings.begin(), {said, number});
        } else readings = {{said, number}};
        for (const bool whole : {true, false}) {                     // first by what was said, then by how it sounds
            std::optional<Where> missed;
            for (const auto& [words, n] : readings) {
                for (auto& [street, in] : divided(words, town, whole)) {
                    Where w = street_(street, in, n, !whole);
                    if (w.is != Is::NotThere && w.is != Is::NoTown) return w;
                    missed = std::move(w);
                    if (!whole && !town.empty()) break;
                }
            }
            if (!whole && missed) return *missed;
        }
        return {};
    }
    // The town among the words of an address, where nobody said it apart: at its end or its beginning.
    std::vector<std::pair<Words, Words>> divided(const Words& words, const Words& town, bool whole) {
        if (!town.empty()) return {{words, town}};
        std::vector<std::pair<Words, Words>> out;
        out.push_back({words, {}});
        for (size_t n = std::min<size_t>(3, words.size() - 1); n > 0; --n) {
            const Words end = part(words, words.size() - n, words.size()), left = part(words, 0, words.size() - n);
            const Words begin = part(words, 0, n), right = part(words, n, words.size());
            for (const auto& [t, s] : {std::pair(end, left), std::pair(begin, right)}) {
                if (std::all_of(s.begin(), s.end(), [](const auto& w) { return wayKind(w); }) || std::any_of(t.begin(), t.end(), [](const auto& w) { return digits(w) || wayKind(w); })) continue;
                const auto of = towns(t, !whole);
                if (!of.empty() && of[0].cls <= Village) out.push_back({s, t});
            }
        }
        return out;
    }

    Where street_(const Words& words, const Words& town, const std::string& number, bool heard) {
        Where w;
        w.asked = m_wish->street.empty() ? join(words, 0, words.size()) : m_wish->street;
        if (!town.empty()) {
            const auto of = towns(town, heard);
            w.town = join(town, 0, town.size());
            if (of.empty()) return w.is = Is::NoTown, w;
            const bool sure = clear(of);
            std::vector<Way> all;
            size_t from = 0;                                         // of which of the settlements they are
            bool doubt = false;
            for (const bool wide : {false, true}) {                  // in the town itself, in whichever of the name has it, before what is only near
                if (heard && wide) break;
                for (size_t i = 0; i < of.size() && !(sure && !all.empty() && from == 0); ++i) {
                    const auto some = grouped(streets(words, [&](const Hit& h) { return wide ? by(of[i], h) : in(of[i], h); }, heard ? &of[i] : nullptr), 4);
                    if (some.empty()) continue;
                    if (all.empty()) from = i, doubt = false;
                    all.insert(all.end(), some.begin(), some.end());
                    doubt = doubt || m_doubt || (wide && (of[i].cls <= Village || std::none_of(some.begin(), some.end(), [&](const Way& s) { return s.town.ids.count(of[i].parent) > 0; })));   // of the town beside it, and not of the one that a part belongs to: asked
                }
                if (!all.empty()) break;
            }
            if (all.empty()) {
                w.is = Is::NotThere, w.town = of[0].name;
                if (sure) w.found = {meant(of)};
                return w;
            }
            w = among(std::move(w), all, number, all.size() == 1 && !doubt);
            // Of several towns of the name one has the street, but not the house: the map may lack the street in the one that is meant.
            if (!sure && !number.empty() && w.found[0].house == Target::House::Street) w.is = Is::Which;
            return w;
        }
        // No town was said: where the car is, else the only one, else the one that is much nearer than all others.
        const auto& here = mine();
        auto all = here.name.empty() ? std::vector<Way>{} : grouped(streets(words, [&](const Hit& h) { return in(here, h); }, heard ? &here : nullptr), 4);
        if (!all.empty()) return among(std::move(w), all, number, all.size() == 1 && !m_doubt);
        all = grouped(streets(words, [](const Hit&) { return true; }, nullptr), 12);
        if (all.empty()) return w.is = Is::NotThere, w;
        const bool near = m_wish->here && all.size() > 1 && all[0].at.cost < 10000 && all[1].at.cost > 3 * all[0].at.cost;
        if (all.size() == 1 || near) return among(std::move(w), {all[0]}, number, !m_doubt);
        w = among(std::move(w), all, number, false);
        if (all.size() > 3) w.is = Is::WhichTown, w.asked = all[0].at.name;
        return w;
    }
    Where among(Where w, const std::vector<Way>& all, const std::string& number, bool clear) {
        w.is = clear ? Is::Clear : Is::Which;
        for (const auto& s : all) {
            if (w.found.size() == 3) break;
            w.found.push_back(target(s.at, s.town.name));
            if (!number.empty()) house(w, s.ids, number);
        }
        return w;
    }

    // ---- Houses.

    std::vector<House> houses(int64_t street) {
        Statement s(m_db, "select p.lat, p.lon, number.\"all\" from number join p on p.id=number.street where street=?");      // of an index without them: nothing
        s.bind(1, street);
        std::vector<House> out;
        if (!s.s || !s.step()) return out;
        int64_t lat = s.number(0), lon = s.number(1);
        const auto* at = static_cast<const unsigned char*>(sqlite3_column_blob(s.s, 2));
        const auto* end = at + sqlite3_column_bytes(s.s, 2);
        bool good = true;
        const auto next = [&] {
            uint64_t v = 0;
            for (int shift = 0; shift < 64; shift += 7) {
                if (at == end) return good = false, uint64_t(0);
                v |= uint64_t(*at & 0x7f) << shift;
                if (!(*at++ & 0x80)) return v;
            }
            return good = false, uint64_t(0);
        };
        const auto step = [&] { const uint64_t v = next(); return int64_t(v >> 1) ^ -int64_t(v & 1); };
        for (uint64_t number = 0; good && at < end;) {
            const uint64_t v = next();
            std::string rest;
            if (v & 1) {
                const uint64_t n = next();
                if (!good || n > uint64_t(end - at)) break;
                rest.assign(reinterpret_cast<const char*>(at), n), at += n;
            }
            number += v >> 1, lat += step(), lon += step();
            if (good) out.push_back({number, rest, {double(lat) / 1e5, double(lon) / 1e5}});
        }
        return out;
    }
    // The house of that number; else the nearest that is known on this street, of the same side at an equal distance; else the street stays.
    void house(Where& w, const std::vector<int64_t>& streets, const std::string& asked) {
        size_t n = 0;
        while (n < asked.size() && digits(asked.substr(n, 1))) ++n;
        const uint64_t number = n && n < 6 ? std::stoul(asked.substr(0, n)) : 0;
        std::string rest = asked.substr(n);
        const auto written = [](uint64_t number, std::string rest) {
            for (char& c : rest) c = char(std::toupper(static_cast<unsigned char>(c)));
            return std::to_string(number) + rest;
        };
        w.number = number ? written(number, rest) : asked;
        auto& to = w.found.back();
        to.house = Target::House::Street;
        double best = Never;
        std::optional<House> found;
        for (const auto street : streets)
            for (auto& h : houses(street)) {
                const double away = std::abs(double(h.number) - double(number));
                const double cost = away * 4 + (uint64_t(away) % 2 ? 2 : 0) + (h.rest == rest ? 0 : h.rest.empty() ? 0.5 : 1);
                if (number && away <= 30 && cost < best) best = cost, found = std::move(h);
            }
        if (!found) return;
        to.house = best == 0 ? Target::House::There : Target::House::Other;
        to.other = written(found->number, found->rest);
        auto& p = to.place;
        std::string street = p.name;                                 // its number is not cut, but the street before it
        const std::string tail = " " + to.other;
        while (street.size() + tail.size() >= sizeof p.name) street.pop_back();
        while (!street.empty() && (static_cast<unsigned char>(street.back()) & 0xC0) == 0x80 && !whole(street)) street.pop_back();
        put(p.name, street + tail);
        put(p.id, std::string(p.id) + "." + to.other);
        p.latitude = found->at.latitude, p.longitude = found->at.longitude;
    }
    static bool whole(const std::string& s) {                        // its last letter is
        size_t n = 1;
        while (n < s.size() && (static_cast<unsigned char>(s[s.size() - n]) & 0xC0) == 0x80) ++n;
        const auto first = static_cast<unsigned char>(s[s.size() - n]);
        return n == (first >= 0xF0 ? 4u : first >= 0xE0 ? 3u : first >= 0xC0 ? 2u : 1u);
    }

    // ---- Everything else that has a name, or is of a kind.

    Where thing(const Words& said, const Words& town, const std::string& number) {
        Where w;
        w.asked = m_wish->place;
        Several of;
        if (!town.empty()) {
            of = towns(town, true);
            w.town = m_wish->town;
            if (of.empty()) return w.is = Is::NoTown, w;
            if (clear(of)) of.resize(1);
            w.town = of[0].name;
        }
        const auto from = m_wish->near_destination && m_wish->destination ? m_wish->destination : !of.empty() ? std::optional(of[0].at) : m_wish->here;

        // A kind: "petrol station", "the nearest pharmacy", "tankstelle turda". The nearest is meant.
        Words plain;
        for (const auto& s : said)
            if (!any(s, {"nearest", "closest", "next", "nearby", "near", "me", "a", "an", "the", "some", "any", "here", "around", "cea", "mai", "apropiata", "apropiat", "o", "un",
                         "langa", "mine", "nachste", "die", "der", "in", "din", "to"})) plain.push_back(s);
        for (const bool one : {false, true}) {
            if (one) for (auto& s : plain) if (s.size() > 3 && s.back() == 's') s.pop_back();        // "petrol stations"
            if (plain.empty()) break;
            const auto [is, rest] = kindOf(plain);
            if (!is) continue;
            auto at = from;
            if (of.size() > 1) return inEach(std::move(w), of, [&](const Settled& t) { auto some = nearest(is, t.at, 1); std::erase_if(some, [&](const Hit& h) { return length(h.at, t.at) > 15000; }); return some; });
            if (!rest.empty()) {
                const auto there = towns(rest);
                if (!clear(there)) continue;                         // "Hotel Continental"
                at = there[0].at, w.town = there[0].name;
            }
            if (!at) break;
            const auto some = nearest(is, *at, 1);
            if (some.empty()) return w.is = Is::NotThere, w;
            w.is = Is::Clear, w.found = {target(some[0])};
            return w;
        }

        if (of.empty()) {
            const auto all = towns(said);
            const auto near = named(said, from, [](const Hit& h) { return h.cls >= Thing; });
            // A village and something of its name elsewhere, nearer: which?  Its own bus stop is no such thing, and a town is a town.
            if (!all.empty()) {
                const auto exact = !near.empty() && split(fold(near[0].name)) == said && m_wish->here ? length(*m_wish->here, near[0].at) : Never;
                const bool besides = all[0].cls > Town && 3 * exact < length(m_wish->here.value_or(Point{}), all[0].at) && !in(all[0], near[0]);
                w = settlement(said, number, false);
                if (!besides) return w;
                w.is = Is::Which;
                w.found.insert(w.found.begin(), target(near[0]));
                if (w.found.size() > 3) w.found.resize(3);
                return w;
            }
            if (!near.empty()) return best(std::move(w), near, said, number);
            Words town_ = said;                                      // "Turda city"
            std::erase_if(town_, [](const auto& s) { return any(s, {"city", "town", "village", "orasul", "orasului", "satul", "comuna", "stadt"}); });
            if (const auto all_ = towns(town_, true); clear(all_) || (!all_.empty() && all_[0].slips <= 1)) return settlement(town_, number);
            if (const auto right = corrected(said); right != said)
                if (const auto other = named(right, from, [](const Hit& h) { return h.cls >= Thing; }); !other.empty()) return best(std::move(w), other, right, number);
            return w.is = Is::NotThere, w;
        }
        if (of.size() > 1) return inEach(std::move(w), of, [&](const Settled& t) { return named(said, t.at, [&](const Hit& h) { return h.cls == Thing && in(t, h); }); });
        const auto inside = [&](const Hit& h) { return h.cls >= Thing && in(of[0], h); };
        for (const auto& words : {said, corrected(said)})
            if (const auto some = named(words, of[0].at, inside); !some.empty()) return best(std::move(w), some, words, number);
        w.is = Is::NotThere, w.found = {target(of[0])};
        return w;
    }
    // The best in each of the towns that may be meant: where only one has it, that one is.
    template <class Find> Where inEach(Where w, const Several& of, Find find) {
        for (const auto& t : of) {
            if (w.found.size() == 3) break;
            if (const auto some = find(t); !some.empty()) w.found.push_back(target(some[0], t.name));
        }
        w.is = w.found.empty() ? Is::NotThere : w.found.size() == 1 ? Is::Clear : Is::Which;
        return w;
    }
    Where best(Where w, const Hits& hits, const Words& said, const std::string& number) {
        const Hit& first = hits[0];
        if (first.cls == Street) return address(said, number, m_wish->town.empty() ? Words{} : split(fold(m_wish->town)));
        w.is = Is::Clear;
        w.found = {target(first)};
        for (const auto& h : hits) {                                 // of one name the nearest is meant; the same thing may be there under several
            if (&h == &first || h.cost - first.cost >= Clear || h.name == first.name || length(h.at, first.at) < 1000 || w.found.size() == 3) continue;
            if (split(fold(first.name)) == said) break;              // it is called just so
            w.is = Is::Which;
            w.found.push_back(target(h));
        }
        return w;
    }

    // ----

    Target target(const Settled& s) {
        Target t;
        put(t.place.id, "p" + std::to_string(*s.ids.begin()));
        t.name = s.name;
        put(t.place.name, t.name);
        put(t.place.where, s.parent ? one("select name from p where id=?", s.parent) : "");
        if (std::string_view(t.place.where) == t.place.name) t.place.where[0] = '\0';
        t.place.latitude = s.at.latitude, t.place.longitude = s.at.longitude;
        t.settlement = true;
        return t;
    }
    // The first of them, as it is told: a town by its name alone, unless there is another of that name.
    Target meant(const Several& of) {
        Target t = target(of[0]);
        if (of[0].cls <= Town && std::count_if(of.begin(), of.end(), [&](const auto& o) { return o.name == of[0].name; }) == 1) t.place.where[0] = '\0';
        return t;
    }
    Target target(const Hit& h, std::string town = {}) {
        Target t;
        const std::string label = h.kind ? one("select label from kind where id=?", h.kind) : "";
        if (town.empty() && h.town) town = one("select name from p where id=?", h.town);
        put(t.place.id, "p" + std::to_string(h.id));
        t.name = h.name.empty() ? label : h.name;
        put(t.place.name, t.name);
        put(t.place.where, town);
        t.place.latitude = h.at.latitude, t.place.longitude = h.at.longitude;
        return t;
    }

    const Whither* m_wish = nullptr;
    std::vector<Settlement> m_settlements;
    bool m_doubt = false;                                            // of the streets found last: they are not what was said, but may be meant
    Settled m_mine;
    Point m_mineAt;
};

std::string upper(std::string s) {                                   // "Strada Farului", as it was asked for
    if (std::any_of(s.begin(), s.end(), [](unsigned char c) { return std::isupper(c); })) return s;
    for (size_t i = 0; i < s.size(); ++i)
        if (!i || s[i - 1] == ' ') s[i] = char(std::toupper(static_cast<unsigned char>(s[i])));
    return s;
}

}  // namespace

std::string sound(const std::string& folded) { return soundOf(folded); }

double misheard(const std::string& a, const std::string& b) {
    if (std::abs(double(a.size()) - double(b.size())) > 4) return Never;
    std::vector<double> was(b.size() + 1), is(b.size() + 1);
    const auto lost = [](char c) { return vowel(c) || c == 'h' ? 0.5 : 1.0; };
    for (size_t j = 1; j <= b.size(); ++j) was[j] = was[j - 1] + lost(b[j - 1]);
    for (size_t i = 1; i <= a.size(); ++i) {
        is[0] = was[0] + lost(a[i - 1]);
        for (size_t j = 1; j <= b.size(); ++j) is[j] = std::min({was[j] + lost(a[i - 1]), is[j - 1] + lost(b[j - 1]), was[j - 1] + other(a[i - 1], b[j - 1])});
        std::swap(was, is);
    }
    return was[b.size()];
}

std::string name(const Target& t) {
    const std::string name = t.place.name, where = t.place.where;
    return where.empty() || where == name ? name : name + (t.settlement ? ", near " : ", ") + where;
}

std::string distance(double metres) {
    char out[32];
    if (metres < 975) std::snprintf(out, sizeof out, "%d metres", std::max(50, int(std::lround(metres / 50)) * 50));
    else if (metres < 9950) {
        std::snprintf(out, sizeof out, "%.1f", metres / 1000);
        std::string s = out;
        if (s.size() > 2 && s.substr(s.size() - 2) == ".0") s.resize(s.size() - 2);
        return s + (s == "1" ? " kilometre" : " kilometres");
    } else std::snprintf(out, sizeof out, "%ld kilometres", std::lround(metres / 1000));
    return out;
}

std::string duration(uint32_t seconds) {
    uint32_t minutes = std::max(1u, (seconds + 30) / 60);
    if (minutes >= 60) minutes = (minutes + 2) / 5 * 5;
    const auto of = [](uint32_t n, const char* what) { return std::to_string(n) + " " + what + (n == 1 ? "" : "s"); };
    return minutes < 60 ? of(minutes, "minute") : of(minutes / 60, "hour") + (minutes % 60 ? " " + of(minutes % 60, "minute") : "");
}

std::string houseNote(const Target& t, const std::string& number) {
    const std::string more = t.namesake.empty() ? "" : " " + t.namesake;
    if (t.house == Target::House::Other) return "Number " + number + " isn't on the map, so it goes to number " + t.other + "." + more;
    if (t.house == Target::House::Street) return "Number " + number + " isn't on the map, so it goes to the " + (t.settlement ? "village" : "street") + "." + more;
    return t.namesake;
}

std::string question(const Where& w) {
    const auto join = [](const std::vector<std::string>& all, const char* last) {
        std::string out;
        for (size_t i = 0; i < all.size(); ++i) out += (i ? i + 1 == all.size() ? last : ", " : "") + all[i];
        return out;
    };
    std::vector<std::string> all;
    switch (w.is) {
        case Is::Which: {
            const auto same = [&](auto what) { return std::all_of(w.found.begin(), w.found.end(), [&](const Target& t) { return std::string_view(what(t)) == what(w.found[0]); }); };
            const bool names = same([](const Target& t) { return t.name.c_str(); }), wheres = same([](const Target& t) { return t.place.where; });
            if (w.found.size() == 1) return "Do you mean " + (w.found[0].settlement ? name(w.found[0]) : w.found[0].name + (w.found[0].place.where[0] ? std::string(" in ") + w.found[0].place.where : "")) + "?";
            for (const auto& t : w.found) {
                const std::string in = !t.place.where[0] ? "" : (t.settlement ? "near " : "in ") + std::string(t.place.where);
                all.push_back(names && wheres ? "the one " + distance(t.away) + " away" : names ? in.empty() ? "the one " + distance(t.away) + " away" : in : wheres ? t.name : t.name + (in.empty() ? "" : " " + in));
            }
            return (names ? w.found[0].name + (wheres && w.found[0].place.where[0] ? std::string(", ") + w.found[0].place.where + ": " : " ") : "") + join(all, " or ") + "?";
        }
        case Is::WhichTown:
            for (const auto& t : w.found) all.push_back(t.place.where);
            all.erase(std::unique(all.begin(), all.end()), all.end());
            return "Many towns have a " + w.asked + ". Which town? The nearest are in " + join(all, " and ") + ".";
        case Is::NoTown: return "I find no town called " + upper(w.town) + " on this map.";
        case Is::NotThere:
            if (w.found.empty()) return "I can't find " + upper(w.asked) + " on this map.";
            return "I can't find " + upper(w.asked) + " in " + w.town + ". Shall I take you to " + w.town + "?";
        default: return "";
    }
}

std::unique_ptr<Finder> bundleFinder(const std::string& maps) { return std::make_unique<Decider>(maps); }

}  // namespace system_navigation
