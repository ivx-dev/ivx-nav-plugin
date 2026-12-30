#include "impl/Index.hh"

#include <rapidjson/document.h>

#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <csignal>
#include <ctime>
#include <fstream>
#include <iterator>
#include <optional>
#include <regex>
#include <set>

extern char** environ;

namespace system_navigation {
namespace {

using Json = rapidjson::Value;

std::optional<std::string> whole(const std::string& file, size_t most) {
    std::ifstream in(file, std::ios::binary);
    std::string text(most + 1, '\0');
    if (!in) return std::nullopt;
    in.read(text.data(), std::streamsize(text.size()));
    text.resize(size_t(in.gcount()));
    return text.size() > most ? std::nullopt : std::optional(text);
}
std::string text(const Json& from, const char* key) {
    const auto at = from.FindMember(key);
    return at != from.MemberEnd() && at->value.IsString() ? std::string(at->value.GetString(), at->value.GetStringLength()) : std::string();
}
uint64_t number(const Json& from, const char* key) {
    const auto at = from.FindMember(key);
    return at != from.MemberEnd() && at->value.IsUint64() ? at->value.GetUint64() : 0;
}
bool words(const std::string& s, size_t most) {  // for a person: something, and no control character
    return !s.empty() && s.size() <= most && std::none_of(s.begin(), s.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f; });
}

// What it says on its output, when it ends well within half a minute.
std::optional<std::string> run(const std::vector<std::string>& what) {
    int out[2];
    if (::pipe2(out, O_CLOEXEC)) return std::nullopt;
    std::vector<char*> args;
    for (const auto& one : what) args.push_back(const_cast<char*>(one.c_str()));
    args.push_back(nullptr);
    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_addopen(&files, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&files, out[1], 1);
    posix_spawn_file_actions_addopen(&files, 2, "/dev/null", O_WRONLY, 0);
    pid_t child = 0;
    const int bad = ::posix_spawnp(&child, args[0], &files, nullptr, args.data(), environ);
    posix_spawn_file_actions_destroy(&files);
    ::close(out[1]);
    std::string said;
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    bool late = false;
    while (!bad) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count();
        pollfd one{out[0], POLLIN, 0};
        if (left <= 0 || ::poll(&one, 1, int(left)) <= 0 || said.size() > (1 << 20)) { late = true; break; }
        char some[4096];
        const ssize_t n = ::read(out[0], some, sizeof some);
        if (n <= 0) break;
        said.append(some, size_t(n));
    }
    ::close(out[0]);
    if (bad) return std::nullopt;
    if (late) ::kill(child, SIGKILL);
    int is = 0;
    ::waitpid(child, &is, 0);
    return !late && WIFEXITED(is) && WEXITSTATUS(is) == 0 ? std::optional(said) : std::nullopt;
}

// One entry of a list; none: it is not as it must be.
std::optional<Offer> offer(const Json& one, bool part) {
    if (!one.IsObject()) return std::nullopt;
    Offer o{text(one, "region"), text(one, "name"), text(one, "version"), text(one, "file"), text(one, "url"), text(one, "sha256"), text(one, "attribution"),
            number(one, "size"), number(one, "unpacked"), {}};
    constexpr uint64_t Most = uint64_t(1) << 40;
    if (!isRegion(o.region) || !isVersion(o.version) || !words(o.name, 47) || !words(o.attribution, 95)) return std::nullopt;
    if (!std::regex_match(o.file, std::regex("[A-Za-z0-9][A-Za-z0-9._-]{0,99}")) || !std::regex_match(o.sha256, std::regex("[0-9a-f]{64}"))) return std::nullopt;
    if (!o.url.empty() && (o.url.rfind("https://", 0) != 0 || o.url.size() > 500 || !words(o.url, 500))) return std::nullopt;
    if (!o.size || o.size > Most || !o.unpacked || o.unpacked > Most) return std::nullopt;
    if (!part) return o;
    const auto fits = one.FindMember("fits");
    if (fits == one.MemberEnd() || !fits->value.IsArray() || fits->value.Empty() || fits->value.Size() > 16) return std::nullopt;
    for (const auto& version : fits->value.GetArray()) {
        if (!version.IsString() || !isVersion(version.GetString())) return std::nullopt;
        o.fits.push_back(version.GetString());
    }
    return o;
}

}  // namespace

std::string Offer::signed_there() const {
    std::string digits;
    std::copy_if(version.begin(), version.end(), std::back_inserter(digits), [](unsigned char c) { return std::isdigit(c); });
    return "maps-" + digits + "-" + name_there();
}
bool Offer::same(const Offer& o) const {
    return region == o.region && version == o.version && file == o.file && sha256 == o.sha256 && size == o.size && unpacked == o.unpacked && fits == o.fits;
}

const Offer* Index::find(const std::string& region, bool part) const {
    for (const auto& one : part ? searches : maps)
        if (one.region == region) return &one;
    return nullptr;
}

bool isRegion(const std::string& word) { return std::regex_match(word, std::regex("[a-z][a-z0-9_]*(-[a-z0-9_]+)*")) && word.size() <= 31; }
bool isVersion(const std::string& word) { return std::regex_match(word, std::regex("[0-9][0-9A-Za-z.-]{0,22}")); }

bool isServer(const std::string& address) {
    std::smatch at;
    if (!std::regex_match(address, at, std::regex(R"((https?)://([A-Za-z0-9.-]+|\[[0-9a-fA-F:]+\])(:[0-9]{1,5})?(/[A-Za-z0-9._~/%+-]*)?)"))) return false;
    if (at[1] == "https") return true;
    in_addr four{};
    in6_addr six{};
    std::string host = at[2];
    if (host.front() == '[') return ::inet_pton(AF_INET6, host.substr(1, host.size() - 2).c_str(), &six) == 1 && (IN6_IS_ADDR_LOOPBACK(&six) || (six.s6_addr[0] & 0xfe) == 0xfc);
    if (::inet_pton(AF_INET, host.c_str(), &four) != 1) return false;
    const uint32_t is = ntohl(four.s_addr);
    return is >> 24 == 127 || is >> 24 == 10 || is >> 20 == 0xac1 || is >> 16 == 0xc0a8;
}

Market market(const std::string& file) {
    rapidjson::Document all;
    const auto said = whole(file, 65536);
    if (!said || all.Parse(said->c_str()).HasParseError() || !all.IsObject()) return {};
    Market m{text(all, "server"), text(all, "ca")};
    while (!m.server.empty() && m.server.back() == '/') m.server.pop_back();
    return isServer(m.server) ? m : Market{};
}

bool parse(const std::string& json, Index& index, bool one_alone) {
    rapidjson::Document all;
    if (all.Parse<rapidjson::kParseIterativeFlag>(json.c_str(), json.size()).HasParseError() || !all.IsObject() || number(all, "schema") != (one_alone ? 2 : 1)) return false;
    Index made;
    made.number = number(all, "number");
    made.valid_until = text(all, "valid_until");
    if (!one_alone && (!made.number || !std::regex_match(made.valid_until, std::regex("[0-9]{4}-[0-9]{2}-[0-9]{2}")))) return false;
    if (const auto at = all.FindMember("hosts"); at != all.MemberEnd()) {
        if (!at->value.IsArray()) return false;
        for (const auto& one : at->value.GetArray()) {
            if (!one.IsString()) return false;
            made.hosts.push_back(one.GetString());
        }
    }
    for (const bool part : {false, true}) {
        const auto maps = all.FindMember(part ? "searches" : "maps");
        if (part && maps == all.MemberEnd()) break;
        if (maps == all.MemberEnd() || !maps->value.IsArray() || maps->value.Size() > 64) return false;
        std::set<std::string> seen;
        for (const auto& one : maps->value.GetArray()) {
            auto o = offer(one, part);
            if (!o || !seen.insert(o->region).second) return false;
            (part ? made.searches : made.maps).push_back(std::move(*o));
        }
    }
    if (one_alone && made.maps.size() + made.searches.size() != 1) return false;
    index = std::move(made);
    return true;
}

bool catalogue(const std::string& json, Index& index) {
    rapidjson::Document all;
    if (all.Parse<rapidjson::kParseIterativeFlag>(json.c_str(), json.size()).HasParseError() || !all.IsObject()) return false;
    const auto assets = all.FindMember("assets");
    if (assets == all.MemberEnd() || !assets->value.IsArray()) return false;
    Index made;
    made.depot = true, made.number = 1;
    for (auto& one : assets->value.GetArray()) {
        if (!one.IsObject() || !one.HasMember("about") || !one["about"].IsObject() || !one.HasMember("blob") || !one["blob"].IsObject()) continue;
        Json its(one["about"], all.GetAllocator());       // as the signed file says it: what it is, and the package's file
        its.RemoveMember("url");
        its.AddMember("version", one.HasMember("version") ? one["version"] : Json().Move(), all.GetAllocator());
        for (const char* key : {"file", "size", "sha256"})
            if (one["blob"].HasMember(key)) its.AddMember(rapidjson::StringRef(key), one["blob"][key], all.GetAllocator());
        const bool part = text(its, "part") == "search";
        auto o = offer(its, part);
        if (!o || o->name_there() != text(one, "name") || text(one, "kind") != "map") continue;
        auto& of = part ? made.searches : made.maps;
        const auto had = std::find_if(of.begin(), of.end(), [&](const Offer& at) { return at.region == o->region; });
        if (had == of.end() && of.size() < 64) of.push_back(std::move(*o));
        else if (had != of.end() && o->version > had->version) *had = std::move(*o);
    }
    index = std::move(made);
    return true;
}

// As ivx-bundle's `opened` (meta-ivx-emu): signed by one of the fleet's two keys, of this kind, called as such a list is; only then its payload is looked at.
std::string opened(const std::string& file, const std::string& trust, const std::string& tool, const std::string& work, const std::string& called) {
    bool ours = false;
    for (const char* key : {"/release.pem", "/spare.pem"}) {
        struct stat is {};
        ours = ours || (::stat((trust + key).c_str(), &is) == 0 && is.st_size > 0 && run({tool, "validate", file, "-k", trust + key}));
    }
    const auto says = ours ? run({tool, "read", "--no-progress", file}) : std::nullopt;
    if (!says) return {};
    size_t kinds = 0, names = 0;
    bool kind = false, name = false;
    for (size_t at = 0; at < says->size();) {
        const size_t end = std::min(says->find('\n', at), says->size());
        const std::string line = says->substr(at, end - at);
        at = end + 1;
        if (line.rfind("  - Type: ", 0) == 0) ++kinds, kind = line == "  - Type: ivx-maps";
        if (line.rfind("  Name: ", 0) == 0) ++names, name = called.empty() ? std::regex_match(line, std::regex("  Name: maps-20[0-9]+")) : line == "  Name: " + called;
    }
    if (kinds != 1 || names != 1 || !kind || !name || !run({tool, "dump", "--files", work, file})) return {};
    struct stat is {};
    const std::string list = work + "/maps.json";
    if (::lstat(list.c_str(), &is) || !S_ISREG(is.st_mode)) return {};
    return whole(list, 1 << 20).value_or("");
}

std::string today() {
    const time_t now = ::time(nullptr);
    tm is{};
    char out[16];
    ::gmtime_r(&now, &is);
    return {out, std::strftime(out, sizeof out, "%Y-%m-%d", &is)};
}

}  // namespace system_navigation
