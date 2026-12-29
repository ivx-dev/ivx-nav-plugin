#include "impl/Places.hh"

#include "impl/Search.hh"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <map>
#include <sstream>
#include <unistd.h>

namespace system_navigation {
namespace {

std::string idOf(double latitude, double longitude) {
    char id[32];
    std::snprintf(id, sizeof id, "k%.5f,%.5f", latitude, longitude);
    return id;
}
template <size_t N> bool put(char (&to)[N], const std::string& from) {
    if (from.size() >= N) return false;
    std::memcpy(to, from.c_str(), from.size() + 1);
    return true;
}
std::string line(std::string s) {  // of one line and one field
    std::replace_if(s.begin(), s.end(), [](unsigned char c) { return c < 0x20; }, ' ');
    return s;
}
// Whole or not at all, also when the power goes.
bool keep(const std::string& file, const std::string& text) {
    const std::string next = file + ".new";
    const int fd = ::open(next.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    bool good = fd >= 0 && ::write(fd, text.data(), text.size()) == ssize_t(text.size()) && ::fsync(fd) == 0;
    if (fd >= 0) good = ::close(fd) == 0 && good;
    good = good && std::rename(next.c_str(), file.c_str()) == 0;
    if (!good) return ::unlink(next.c_str()), false;
    if (const int dir = ::open(file.substr(0, file.rfind('/')).c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC); dir >= 0) ::fsync(dir), ::close(dir);
    return true;
}

}  // namespace

std::string written(const system_navigation_NavPlace& p) {
    char at[64];
    std::snprintf(at, sizeof at, "%.7f\t%.7f\t", p.latitude, p.longitude);
    return at + line(p.name) + "\t" + line(p.where);
}

bool read(const std::string& text, system_navigation_NavPlace& p) {
    std::istringstream fields(text);
    std::string latitude, longitude, name, where;
    if (!std::getline(fields, latitude, '\t') || !std::getline(fields, longitude, '\t') || !std::getline(fields, name, '\t')) return false;
    std::getline(fields, where);
    p = {};
    char *a = nullptr, *b = nullptr;
    p.latitude = std::strtod(latitude.c_str(), &a), p.longitude = std::strtod(longitude.c_str(), &b);
    if (latitude.empty() || longitude.empty() || *a || *b || !(std::abs(p.latitude) <= 90) || !(std::abs(p.longitude) <= 180)) return false;
    return put(p.id, idOf(p.latitude, p.longitude)) && put(p.name, name) && put(p.where, where);
}

KeptPlaces::KeptPlaces(std::string file) : m_file(std::move(file)) {
    std::ifstream in(m_file);
    if (!in) return;
    bool good = true;
    for (std::string text; good && std::getline(in, text);) {
        const auto tab = text.find('\t');
        const std::string kind = text.substr(0, tab);
        Kept one{};
        one.saved = kind == "saved";
        good = !in.eof() && tab != text.npos && (one.saved || kind == "went") && read(text.substr(tab + 1), one.place);
        if (!good) break;
        if (size_t(std::count_if(m_all.begin(), m_all.end(), [&](const Kept& k) { return k.saved == one.saved; })) < Most) m_all.push_back(one);
    }
    std::stable_partition(m_all.begin(), m_all.end(), [](const Kept& k) { return k.saved; });
    if (!good) std::rename(m_file.c_str(), (m_file + ".unreadable").c_str());
}

const KeptPlaces::Kept* KeptPlaces::find(const std::string& id) const {
    const auto at = std::find_if(m_all.begin(), m_all.end(), [&](const Kept& k) { return id == k.place.id; });
    return at == m_all.end() ? nullptr : &*at;
}
const KeptPlaces::Kept* KeptPlaces::find(const system_navigation_NavPlace& p) const { return find(idOf(p.latitude, p.longitude)); }

void KeptPlaces::put(Kept one) {
    ::system_navigation::put(one.place.id, idOf(one.place.latitude, one.place.longitude));
    m_all.erase(std::remove_if(m_all.begin(), m_all.end(), [&](const Kept& k) { return !std::strcmp(k.place.id, one.place.id); }), m_all.end());
    const auto history = std::find_if(m_all.begin(), m_all.end(), [](const Kept& k) { return !k.saved; });
    m_all.insert(one.saved ? m_all.begin() : history, one);
    size_t went = 0;
    m_all.erase(std::remove_if(m_all.begin(), m_all.end(), [&](const Kept& k) { return !k.saved && ++went > Most; }), m_all.end());
    write();
}

void KeptPlaces::went(const system_navigation_NavPlace& to) {
    const auto* had = find(to);
    if (had && had->saved) return;  // it stands where a person put it
    put({to, false});
}

bool KeptPlaces::save(const system_navigation_NavPlace& place, bool saved) {
    const auto* had = find(place);
    if ((had && had->saved) == saved) return true;
    if (saved && size_t(std::count_if(m_all.begin(), m_all.end(), [](const Kept& k) { return k.saved; })) >= Most) return false;
    put({place, saved});  // no longer saved, it is history's newest
    return true;
}

bool KeptPlaces::forget(const std::string& id) {
    const auto at = std::find_if(m_all.begin(), m_all.end(), [&](const Kept& k) { return id == k.place.id; });
    if (at == m_all.end()) return false;
    m_all.erase(at);
    write();
    return true;
}

bool KeptPlaces::forgetHistory() {
    m_all.erase(std::remove_if(m_all.begin(), m_all.end(), [](const Kept& k) { return !k.saved; }), m_all.end());
    write();
    return true;
}

void KeptPlaces::write() {
    std::string text;
    for (const auto& k : m_all) text += (k.saved ? "saved\t" : "went\t") + ::system_navigation::written(k.place) + "\n";
    m_written = keep(m_file, text);
}

// ----

NamedPlaces::NamedPlaces(std::string file) : m_file(std::move(file)) {
    std::ifstream in(m_file);
    for (std::string text; std::getline(in, text);) {                // one that cannot be read is passed over
        const auto kind = text.find('\t'), name = text.find('\t', kind == text.npos ? kind : kind + 1);
        Named one{};
        if (name == text.npos || !read(text.substr(name + 1), one.place)) continue;
        one.name = text.substr(kind + 1, name - kind - 1);
        const bool named = text.compare(0, kind, "named") == 0;
        if (named ? one.name.empty() : text.compare(0, kind, "last") != 0) continue;
        auto& all = named ? m_all : m_last;
        if (all.size() < (named ? Most : 2)) all.push_back(std::move(one));
    }
}

std::string NamedPlaces::called(const std::string& said) {
    static const std::map<std::string, std::string> same{
        {"acasa", "home"}, {"casa", "home"}, {"casa mea", "home"}, {"zuhause", "home"}, {"nach hause", "home"}, {"zu hause", "home"}, {"дом", "home"}, {"домой", "home"},
        {"house", "home"}, {"home address", "home"}, {"at home", "home"}, {"home place", "home"},
        {"office", "work"}, {"workplace", "work"}, {"job", "work"}, {"serviciu", "work"}, {"la serviciu", "work"}, {"munca", "work"}, {"la munca", "work"}, {"lucru", "work"},
        {"birou", "work"}, {"arbeit", "work"}, {"buro", "work"}, {"работа", "work"},
        {"last one", "last"}, {"last place", "last"}, {"last destination", "last"}, {"previous one", "last"}, {"previous destination", "last"}, {"previous", "last"}, {"last time", "last"},
        {"last address", "last"}, {"ultima", "last"}, {"ultima destinatie", "last"}, {"ultimul", "last"}, {"ultimul loc", "last"}, {"letztes ziel", "last"}, {"letzte", "last"}, {"letzte ziel", "last"}};
    std::string name;
    for (const unsigned char c : fold(said)) {                       // words with one space between them
        if (std::isalnum(c) || c >= 0x80) name += char(c);
        else if (!name.empty() && name.back() != ' ') name += ' ';
    }
    while (!name.empty() && name.back() == ' ') name.pop_back();
    for (const std::string before : {"to ", "my ", "the ", "our ", "mein ", "meine ", "das ", "die "})
        if (name.size() > before.size() && name.compare(0, before.size(), before) == 0) name.erase(0, before.size());
    const auto at = same.find(name);
    return at == same.end() ? name : at->second;
}

const NamedPlaces::Named* NamedPlaces::find(const std::string& name) const {
    const auto at = std::find_if(m_all.begin(), m_all.end(), [&](const Named& n) { return n.name == name; });
    return at == m_all.end() ? nullptr : &*at;
}

const system_navigation_NavPlace* NamedPlaces::last(const system_navigation_NavPlace* besides) const {
    const std::string not_ = besides ? idOf(besides->latitude, besides->longitude) : "";
    for (const auto& n : m_last)
        if (not_ != n.place.id) return &n.place;
    return nullptr;
}

bool NamedPlaces::save(const std::string& name, const system_navigation_NavPlace& place) {
    const auto at = std::find_if(m_all.begin(), m_all.end(), [&](const Named& n) { return n.name == name; });
    if (at == m_all.end() && m_all.size() >= Most) return false;
    if (at != m_all.end()) m_all.erase(at);
    m_all.insert(m_all.begin(), {name, place});
    ::system_navigation::put(m_all.front().place.id, idOf(place.latitude, place.longitude));
    write();
    return true;
}

bool NamedPlaces::drop(const std::string& name) {
    const auto at = std::find_if(m_all.begin(), m_all.end(), [&](const Named& n) { return n.name == name; });
    if (at == m_all.end()) return false;
    m_all.erase(at);
    write();
    return true;
}

void NamedPlaces::forget(const std::string& id) {
    const auto is = [&](const Named& n) { return id == n.place.id; };
    m_all.erase(std::remove_if(m_all.begin(), m_all.end(), is), m_all.end());
    m_last.erase(std::remove_if(m_last.begin(), m_last.end(), is), m_last.end());
    write();
}

void NamedPlaces::forgetLast() {
    m_last.clear();
    write();
}

void NamedPlaces::went(const system_navigation_NavPlace& to) {
    Named one{"", to};
    ::system_navigation::put(one.place.id, idOf(to.latitude, to.longitude));
    m_last.erase(std::remove_if(m_last.begin(), m_last.end(), [&](const Named& n) { return !std::strcmp(n.place.id, one.place.id); }), m_last.end());
    m_last.insert(m_last.begin(), std::move(one));
    if (m_last.size() > 2) m_last.resize(2);
    write();
}

void NamedPlaces::write() {
    std::string text;
    for (const auto& n : m_all) text += "named\t" + line(n.name) + "\t" + ::system_navigation::written(n.place) + "\n";
    for (const auto& n : m_last) text += "last\t\t" + ::system_navigation::written(n.place) + "\n";
    m_written = keep(m_file, text);
}

}  // namespace system_navigation
