#include "impl/Package.hh"

#include <zlib.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <vector>

namespace system_navigation {

// ---- FIPS 180-4. Its own, because the sum of what came before a break has to be kept, which the libraries' does not offer.

namespace {
constexpr uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
    0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
    0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
    0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
    0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
uint32_t turned(uint32_t x, int n) { return x >> n | x << (32 - n); }
std::string hexed(const uint8_t* p, size_t n) {
    static const char digits[] = "0123456789abcdef";
    std::string out;
    for (size_t i = 0; i < n; ++i) out += digits[p[i] >> 4], out += digits[p[i] & 15];
    return out;
}
int digit(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }
}  // namespace

void Sha256::block(const uint8_t* p) {
    uint32_t w[64], s[8];
    for (int i = 0; i < 16; ++i) w[i] = uint32_t(p[4 * i]) << 24 | uint32_t(p[4 * i + 1]) << 16 | uint32_t(p[4 * i + 2]) << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; ++i)
        w[i] = w[i - 16] + (turned(w[i - 15], 7) ^ turned(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (turned(w[i - 2], 17) ^ turned(w[i - 2], 19) ^ w[i - 2] >> 10);
    std::copy(m_h, m_h + 8, s);
    for (int i = 0; i < 64; ++i) {
        const uint32_t one = s[7] + (turned(s[4], 6) ^ turned(s[4], 11) ^ turned(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + K[i] + w[i];
        const uint32_t two = (turned(s[0], 2) ^ turned(s[0], 13) ^ turned(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        std::copy_backward(s, s + 7, s + 8);
        s[4] += one;
        s[0] = one + two;
    }
    for (int i = 0; i < 8; ++i) m_h[i] += s[i];
}

void Sha256::add(const void* data, size_t size) {
    const auto* p = static_cast<const uint8_t*>(data);
    size_t had = m_size % 64;
    m_size += size;
    if (had) {
        const size_t n = std::min(size, 64 - had);
        std::copy(p, p + n, m_rest + had);
        p += n, size -= n, had += n;
        if (had < 64) return;
        block(m_rest);
    }
    for (; size >= 64; p += 64, size -= 64) block(p);
    std::copy(p, p + size, m_rest);
}

std::string Sha256::hex() const {
    Sha256 end = *this;
    const uint64_t bits = m_size * 8;
    const uint8_t one = 0x80, zero = 0;
    end.add(&one, 1);
    while (end.m_size % 64 != 56) end.add(&zero, 1);
    uint8_t size[8], out[32];
    for (int i = 0; i < 8; ++i) size[i] = uint8_t(bits >> (56 - 8 * i));
    end.add(size, 8);
    for (int i = 0; i < 32; ++i) out[i] = uint8_t(end.m_h[i / 4] >> (24 - 8 * (i % 4)));
    return hexed(out, 32);
}

std::string Sha256::kept() const {
    std::vector<uint8_t> all;
    for (uint32_t h : m_h) for (int i = 24; i >= 0; i -= 8) all.push_back(uint8_t(h >> i));
    for (int i = 56; i >= 0; i -= 8) all.push_back(uint8_t(m_size >> i));
    all.insert(all.end(), m_rest, m_rest + m_size % 64);
    return hexed(all.data(), all.size());
}

bool Sha256::restore(const std::string& kept) {
    std::vector<uint8_t> all;
    for (size_t i = 0; i + 1 < kept.size(); i += 2) {
        if (digit(kept[i]) < 0 || digit(kept[i + 1]) < 0) return false;
        all.push_back(uint8_t(digit(kept[i]) << 4 | digit(kept[i + 1])));
    }
    if (kept.size() % 2 || all.size() < 40) return false;
    uint64_t size = 0;
    for (int i = 32; i < 40; ++i) size = size << 8 | all[i];
    if (all.size() != 40 + size % 64) return false;
    for (int i = 0; i < 8; ++i) m_h[i] = uint32_t(all[4 * i]) << 24 | uint32_t(all[4 * i + 1]) << 16 | uint32_t(all[4 * i + 2]) << 8 | all[4 * i + 3];
    m_size = size;
    std::copy(all.begin() + 40, all.end(), m_rest);
    return true;
}

// ---- What a package may lay.

std::string safeName(std::string name) {
    while (name.rfind("./", 0) == 0) name.erase(0, 2);
    while (!name.empty() && name.back() == '/') name.pop_back();
    if (name.empty() || name.size() > 200 || name.front() == '/') return {};
    std::istringstream parts(name + "/");
    for (std::string part; std::getline(parts, part, '/');)
        if (part.empty() || part == "." || part == "..") return {};
    for (const unsigned char c : name)
        if (c < 0x20 || c == 0x7f || c == '\\') return {};
    return name;
}

struct Unpacker::Zip {
    z_stream s{};
    std::vector<char> out = std::vector<char>(256 * 1024);
    Zip() { inflateInit2(&s, 15 + 16); }
    ~Zip() { inflateEnd(&s); }
};

Unpacker::Unpacker(std::string folder, uint64_t most) : m_folder(std::move(folder)), m_most(most), m_zip(std::make_unique<Zip>()) {}
Unpacker::~Unpacker() { close(); }
void Unpacker::close() {
    if (m_file >= 0) ::close(m_file);
    m_file = -1;
}
bool Unpacker::no(const std::string& why) {
    if (m_problem.empty()) m_problem = why;
    return false;
}
bool Unpacker::finished() const { return m_between && m_zeros >= 2; }

bool Unpacker::add(const char* data, size_t size) {
    if (!m_problem.empty()) return false;
    auto& s = m_zip->s;
    s.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data));
    s.avail_in = uInt(size);
    while (s.avail_in) {
        const auto* from = s.next_in;
        s.next_out = reinterpret_cast<Bytef*>(m_zip->out.data());
        s.avail_out = uInt(m_zip->out.size());
        const int is = inflate(&s, Z_NO_FLUSH);
        const size_t used = size_t(s.next_in - from), made = m_zip->out.size() - s.avail_out;
        if (is != Z_OK && is != Z_STREAM_END) return no("it is not a package");
        m_sum.add(from, used);
        m_taken += used;
        m_out += made;
        m_between = false;
        if (m_out > m_most + m_most / 8 + (64u << 20)) return no("it is larger than the list says");
        if (!tar(m_zip->out.data(), made)) return false;
        if (is != Z_STREAM_END) {
            if (!used && !made) return no("it is not a package");
            continue;
        }
        inflateReset(&s);
        m_between = true;
        if (m_heads) continue;       // a header on two blocks: goes on from the block before
        std::ostringstream mark;     // the name last: it may have blanks
        mark << "1 " << m_taken << ' ' << m_sum.kept() << ' ' << m_unpacked << ' ' << m_left << ' ' << m_in << ' ' << m_pad << ' ' << m_zeros << ' ' << m_out << ' ' << m_name;
        m_mark = mark.str();
    }
    return true;
}

bool Unpacker::tar(const char* p, size_t n) {
    while (n) {
        if (m_left) {
            const size_t some = size_t(std::min<uint64_t>(n, m_left));
            for (size_t at = 0; at < some;) {
                const ssize_t w = ::write(m_file, p + at, some - at);
                if (w < 0 && errno == EINTR) continue;
                if (w <= 0) {
                    m_full = errno == ENOSPC || errno == EDQUOT;
                    return no(std::string("it cannot be written: ") + std::strerror(errno));
                }
                at += size_t(w);
            }
            p += some, n -= some, m_left -= some, m_unpacked += some, m_in += some;
            if (!m_left) close(), m_name.clear();
            continue;
        }
        if (m_pad) {
            const size_t some = size_t(std::min<uint64_t>(n, m_pad));
            p += some, n -= some, m_pad -= some;
            continue;
        }
        const size_t some = std::min(n, sizeof m_head - m_heads);
        std::copy(p, p + some, m_head + m_heads);
        p += some, n -= some, m_heads += some;
        if (m_heads < sizeof m_head) return true;
        m_heads = 0;
        if (!header()) return false;
    }
    return true;
}

bool Unpacker::header() {
    if (std::all_of(m_head, m_head + sizeof m_head, [](char c) { return !c; })) return ++m_zeros, true;
    if (m_zeros) return no("there is something after its end");
    const auto number = [&](size_t at, size_t size, uint64_t& to) {
        to = 0;
        size_t i = at;
        while (i < at + size && m_head[i] == ' ') ++i;
        const size_t begin = i;
        for (; i < at + size && m_head[i] >= '0' && m_head[i] <= '7'; ++i) to = to * 8 + uint64_t(m_head[i] - '0');
        return i > begin && (i == at + size || !m_head[i] || m_head[i] == ' ');
    };
    const auto text = [&](size_t at, size_t size) { return std::string(m_head + at, strnlen(m_head + at, size)); };
    uint64_t said = 0, size = 0, is = 8 * ' ';
    for (size_t i = 0; i < sizeof m_head; ++i) is += i >= 148 && i < 156 ? 0 : static_cast<unsigned char>(m_head[i]);
    if (!number(148, 8, said) || said != is || !number(124, 12, size)) return no("it is not a package");
    const bool ustar = !std::memcmp(m_head + 257, "ustar", 5);
    std::string name = text(0, 100);
    if (const std::string before = ustar ? text(345, std::memcmp(m_head + 257, "ustar  ", 7) ? 155 : 0) : ""; !before.empty()) name = before + "/" + name;
    const char kind = m_head[156];
    if (kind != '0' && kind && kind != '5') return no("it has a link, or what is neither file nor folder");
    if (kind == '5' && (name == "." || name == "./")) return true;
    const std::string safe = safeName(name);
    if (safe.empty()) return no("it has a file with a name that leads elsewhere");
    if (kind == '5') return size ? no("it is not a package") : above(safe + "/x");
    if (size > m_most || m_unpacked > m_most - size) return no("it is larger than the list says");
    if (!above(safe) || !open(safe, true)) return false;
    m_left = size, m_in = 0;
    m_pad = (512 - size % 512) % 512;
    if (!size) close(), m_name.clear();
    return true;
}

// The folders above a file.
bool Unpacker::above(const std::string& name) {
    for (size_t at = name.find('/'); at != name.npos; at = name.find('/', at + 1)) {
        const std::string one = m_folder + "/" + name.substr(0, at);
        struct stat is {};
        if (::mkdir(one.c_str(), 0750) && (errno != EEXIST || ::lstat(one.c_str(), &is) || !S_ISDIR(is.st_mode))) {
            m_full = errno == ENOSPC;
            return no("a folder of it cannot be made");
        }
    }
    return true;
}

bool Unpacker::open(const std::string& name, bool anew) {
    close();
    m_file = ::open((m_folder + "/" + name).c_str(), O_WRONLY | O_NOFOLLOW | O_CLOEXEC | (anew ? O_CREAT | O_TRUNC : 0), 0640);
    if (m_file < 0) {
        m_full = errno == ENOSPC;
        return no(std::string("it cannot be written: ") + std::strerror(errno));
    }
    m_name = name;
    return true;
}

std::string Unpacker::mark() {
    if (m_mark.empty()) return {};
    const int all = ::open(m_folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    const bool down = all >= 0 && ::syncfs(all) == 0;
    if (all >= 0) ::close(all);
    return down ? m_mark : std::string();
}

bool Unpacker::resume(const std::string& mark) {
    std::istringstream in(mark);
    std::string sum, name;
    int form = 0;
    if (!(in >> form >> m_taken >> sum >> m_unpacked >> m_left >> m_in >> m_pad >> m_zeros >> m_out) || form != 1 || !m_sum.restore(sum)) return no("where it was is not known");
    in.get();
    std::getline(in, name);
    m_mark = mark;
    if (!m_left) return name.empty() || no("where it was is not known");
    if (safeName(name) != name || !open(name, false)) return no("where it was is not known");
    struct stat is {};   // cut to what it had then: what came after that comes again
    if (::fstat(m_file, &is) || uint64_t(is.st_size) < m_in || ::ftruncate(m_file, off_t(m_in)) || ::lseek(m_file, 0, SEEK_END) != off_t(m_in)) return no("where it was is not known");
    return true;
}

// ---- The files again, as they are on the disk.

std::string wrongIn(const std::string& folder, const std::function<bool()>& given_up, bool part) {
    namespace fs = std::filesystem;
    std::ifstream list(folder + "/SHA256SUMS");
    if (!list) return "it has no list of its files";
    std::set<std::string> named{"SHA256SUMS"};
    std::vector<char> some(1 << 20);
    for (std::string line; std::getline(list, line);) {
        const std::string name = line.size() > 66 ? safeName(line.substr(66)) : "";
        if (name.empty() || !named.insert(name).second) return "its list of files is none";
        const int file = ::open((folder + "/" + name).c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
        if (file < 0) return name + " is not there";
        Sha256 sum;
        ssize_t n = 0;
        while (!given_up() && (n = ::read(file, some.data(), some.size())) > 0) sum.add(some.data(), size_t(n));
        ::close(file);
        if (given_up()) return "given up";
        if (n < 0 || sum.hex() != line.substr(0, 64)) return name + " is not what it should be";
    }
    std::error_code bad;
    for (const auto& one : fs::recursive_directory_iterator(folder, bad)) {
        if (one.is_directory(bad) && !one.is_symlink(bad)) continue;
        if (!one.is_regular_file(bad) || one.is_symlink(bad) || !named.count(fs::relative(one.path(), folder, bad).string())) return "it has a file that its list does not name";
    }
    if (bad) return "it cannot be read";
    if (part) return named == std::set<std::string>{"SHA256SUMS", "version", "fits", "search.sqlite"} ? "" : "it is no search alone";
    for (const char* wanted : {"version", "tiles.pmtiles", "search.sqlite", "valhalla/valhalla.json", "valhalla/valhalla_tiles.tar", "share/styles/3d/style.json", "share/styles/night/style.json"})
        if (!named.count(wanted)) return std::string(wanted) + " is not in it";
    return {};
}

}  // namespace system_navigation
