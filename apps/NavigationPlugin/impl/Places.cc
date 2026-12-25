#include "impl/Places.hh"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <fstream>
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

// Whole or not at all, also when the power goes.
void KeptPlaces::write() {
    std::string text;
    for (const auto& k : m_all) text += (k.saved ? "saved\t" : "went\t") + ::system_navigation::written(k.place) + "\n";
    const std::string next = m_file + ".new";
    const int fd = ::open(next.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    m_written = fd >= 0 && ::write(fd, text.data(), text.size()) == ssize_t(text.size()) && ::fsync(fd) == 0;
    if (fd >= 0) m_written = ::close(fd) == 0 && m_written;
    m_written = m_written && std::rename(next.c_str(), m_file.c_str()) == 0;
    if (!m_written) return void(::unlink(next.c_str()));
    if (const int dir = ::open(m_file.substr(0, m_file.rfind('/')).c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC); dir >= 0) ::fsync(dir), ::close(dir);
}

}  // namespace system_navigation
