#include "impl/Bundle.hh"

namespace system_navigation {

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

namespace {
struct Look : Bundle {
    using Bundle::Bundle;
    bool good() {
        if (!open()) return false;
        Statement p(m_db, "select id, name, kind, class, lat, lon, town, cell from p limit 1"), words(m_db, "select word from words limit 1"), kinds(m_db, "select label, word from kind, kind_word limit 1");
        if (!p.step() || !words.step() || !kinds.step()) return false;
        Statement names(m_db, "select names.rowid from names where names match ? limit 1");
        names.bind(1, "\"" + words.text(0) + "\"*");
        return names.step();
    }
};
}  // namespace
bool searchable(const std::string& maps) { return Look(maps).good(); }

std::unique_ptr<Search> bundleSearch(const std::string& maps) { return std::make_unique<Bundle>(maps); }

}  // namespace system_navigation
