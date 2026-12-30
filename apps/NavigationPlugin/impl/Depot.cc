#include "impl/Depot.hh"

#include <rapidjson/document.h>

#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <chrono>

namespace system_navigation {

Depot::Said Depot::ask(const std::string& line, const std::function<bool()>& given_up) const {
    struct Socket {
        int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        ~Socket() { if (fd >= 0) ::close(fd); }
    } to;
    sockaddr_un at{};
    at.sun_family = AF_UNIX;
    if (to.fd < 0 || m_socket.size() >= sizeof at.sun_path) return {Is::None, "", ""};
    m_socket.copy(at.sun_path, m_socket.size());
    if (::connect(to.fd, reinterpret_cast<const sockaddr*>(&at), sizeof at)) return {Is::None, "", ""};       // the car's software is older
    if (::send(to.fd, line.data(), line.size(), MSG_NOSIGNAL) != ssize_t(line.size())) return {};
    std::string all;
    for (const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(100); all.empty() || all.back() != '\n';) {
        if (given_up() || std::chrono::steady_clock::now() > end || all.size() > (20u << 20)) return {};
        pollfd one{to.fd, POLLIN, 0};
        if (::poll(&one, 1, 200) <= 0) continue;
        char some[65536];
        const ssize_t n = ::read(to.fd, some, sizeof some);
        if (n <= 0) return {};
        all.append(some, size_t(n));
    }
    return {Is::Good, std::move(all), ""};
}

// What is not good has a word for it, and a sentence that nobody here reads.
static Depot::Said read(Depot::Said said, const char* wanted) {
    if (said.is != Depot::Is::Good) return said;
    rapidjson::Document all;
    if (all.Parse<rapidjson::kParseIterativeFlag>(said.text.c_str(), said.text.size()).HasParseError() || !all.IsObject()) return {};
    const auto text = [&](const char* key) { return all.HasMember(key) && all[key].IsString() ? std::string(all[key].GetString()) : std::string(); };
    if (!all.HasMember("done") || !all["done"].IsTrue()) return {text("why") == "no_depot" ? Depot::Is::None : text("why") == "not_offered" ? Depot::Is::NotThere : Depot::Is::NotReached, "", ""};
    if (!*wanted) return said;
    return {text(wanted).empty() ? Depot::Is::NotReached : Depot::Is::Good, text(wanted), text("ca")};
}

Depot::Said Depot::catalogue(const std::function<bool()>& given_up) const { return read(ask("{\"do\": \"catalog\"}\n", given_up), ""); }

// The words are looked at already (Index.cc): none has a quote in it.
Depot::Said Depot::link(const std::string& name, const std::string& version, const std::string& file, const std::function<bool()>& given_up) const {
    return read(ask("{\"do\": \"link\", \"name\": \"" + name + "\", \"version\": \"" + version + "\", \"file\": \"" + file + "\"}\n", given_up), "url");
}

}  // namespace system_navigation
