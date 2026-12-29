// A region's package on its own: its sum, what may be in it, and going on from where it was (impl/Package.hh).
#include "impl/Index.hh"
#include "impl/Package.hh"

#include <zlib.h>

#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace system_navigation;
namespace fs = std::filesystem;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (false)

static std::string gz(const std::string& block) {
    z_stream s{};
    deflateInit2(&s, 6, Z_DEFLATED, 31, 8, Z_DEFAULT_STRATEGY);
    std::string out(deflateBound(&s, block.size()) + 64, '\0');
    s.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(block.data())), s.avail_in = uInt(block.size());
    s.next_out = reinterpret_cast<Bytef*>(out.data()), s.avail_out = uInt(out.size());
    CHECK(deflate(&s, Z_FINISH) == Z_STREAM_END);
    out.resize(s.total_out);
    deflateEnd(&s);
    return out;
}
static std::string member(const std::string& name, const std::string& what, char kind = '0', const std::string& to = "") {
    std::string h(512, '\0');
    const auto put = [&](size_t at, const std::string& s) { s.copy(h.data() + at, s.size()); };
    char number[16];
    put(0, name), put(100, "0000644"), put(108, "0000000"), put(116, "0000000");
    std::snprintf(number, sizeof number, "%011zo", what.size());
    put(124, number), put(136, "00000000000"), put(148, "        "), h[156] = kind;
    put(157, to), put(257, std::string("ustar\0" "00", 8));
    unsigned sum = 0;
    for (const unsigned char c : h) sum += c;
    std::snprintf(number, sizeof number, "%06o", sum);
    put(148, number);
    h[154] = '\0', h[155] = ' ';
    return h + what + std::string((512 - what.size() % 512) % 512, '\0');
}
static const std::string End(1024, '\0');
static std::string text(const std::string& f) { std::ifstream in(f, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
static std::string fresh() {
    static int n = 0;
    const std::string f = std::string(getenv("TEST_TMPDIR")) + "/into" + std::to_string(++n) + "/deep";
    fs::create_directories(f);
    return f;
}
static bool whole(Unpacker& u, const std::string& p, size_t step) {
    for (size_t at = 0; at < p.size(); at += step)
        if (!u.add(p.data() + at, std::min(step, p.size() - at))) return false;
    return u.finished();
}

int main() {
    // The standard's own examples, and a sum that is kept and taken up at every place.
    const auto of = [](const std::string& s) { Sha256 h; h.add(s.data(), s.size()); return h.hex(); };
    CHECK(of("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(of("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(of("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    CHECK(of(std::string(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    std::string some;
    for (int i = 0; i < 300; ++i) some += char(i * 7);
    for (size_t at = 0; at <= some.size(); ++at) {
        Sha256 one, two;
        one.add(some.data(), at);
        CHECK(two.restore(one.kept()));
        two.add(some.data() + at, some.size() - at);
        CHECK(two.hex() == of(some));
    }
    Sha256 none;
    CHECK(!none.restore("") && !none.restore("zz"));
    std::puts("PASS PK-01 the sum is SHA-256, kept and taken up at every place");

    // A good one, in blocks that cut a file and a header, by any number of bytes at once; taken up at every block by another.
    std::string big;
    for (int i = 0; i < 9000; ++i) big += char(i * i >> 3);
    const std::string tar = member("./version", "town 1\n") + member("a/", "", '5') + member("a/b/big one", big) + member("a/empty", "") + member("z", std::string(512, 'z')) + End;
    for (const size_t cut : {size_t(4096), size_t(1000), size_t(700)}) {
        std::string package;
        std::vector<size_t> ends;
        for (size_t at = 0; at < tar.size(); at += cut) package += gz(tar.substr(at, cut)), ends.push_back(package.size());
        for (const size_t step : {size_t(1), size_t(333), package.size()}) {
            const auto to = fresh();
            Unpacker u(to, big.size() + 519);
            CHECK(whole(u, package, step) && u.sum() == of(package) && u.unpacked() == big.size() + 519);
            CHECK(text(to + "/a/b/big one") == big && text(to + "/version") == "town 1\n" && fs::file_size(to + "/a/empty") == 0 && text(to + "/z") == std::string(512, 'z'));
        }
        for (const size_t end : ends) {
            const auto to = fresh();
            std::string mark;
            {
                Unpacker u(to, big.size() + 519);
                CHECK(u.add(package.data(), end) && u.add(package.data() + end, std::min<size_t>(50, package.size() - end)));   // and a little of what comes after
                mark = u.mark();
                if (mark.empty()) continue;                               // the block ended in a header: nothing to go on from yet
            }
            Unpacker u(to, big.size() + 519);
            CHECK(u.resume(mark) && u.taken() <= end + 50);
            CHECK(whole(u, package.substr(u.taken()), 777) || (u.taken() == package.size() && u.finished()));
            CHECK(u.sum() == of(package) && text(to + "/a/b/big one") == big && text(to + "/z") == std::string(512, 'z'));
        }
    }
    std::puts("PASS PK-02 a package is unpacked in any pieces, and goes on from every block's end with the same files and sum");

    // What it may not have. Nothing is written beside its folder.
    const auto refused = [&](const std::string& what, uint64_t most = 1000) {
        const auto to = fresh();
        Unpacker u(to, most);
        const bool took = whole(u, gz(what), 100);
        for (const auto& one : fs::directory_iterator(fs::path(to).parent_path())) CHECK(one.path().filename() == "deep");
        for (const auto& one : fs::recursive_directory_iterator(to)) CHECK(!one.is_symlink());
        return !took;
    };
    CHECK(!refused(member("fine", "x") + End));
    for (const char* name : {"../x", "a/../../x", "/tmp/x", "a//x", "./../x", "..", "a/..", "a/./x", "a\\x", "a\nx"}) CHECK(refused(member(name, "x") + End));
    CHECK(refused(member("up", "", '2', "..") + member("up/x", "x") + End));      // a link out of it, and through it
    CHECK(refused(member("one", "", '2', "version") + End) && refused(member("one", "", '1', "/etc/passwd") + End));
    CHECK(refused(member("dev", "", '3') + End) && refused(member("fifo", "", '6') + End) && refused(member("long", "x", 'L') + End) && refused(member("pax", "x", 'x') + End));
    CHECK(refused(member("x", std::string(1001, 'x')) + End) && refused(member("x", std::string(600, 'x')) + member("y", std::string(600, 'y')) + End));
    CHECK(refused(member("x", "x") + End + member("y", "y")) && refused(member("x", "x")) && refused("no tar at all" + std::string(600, 'x')) && refused(member("x", "x") + member("x/y", "y") + End));
    CHECK(refused(member("x", "x") + std::string(80 << 20, '\0')));               // no end of nothing
    {
        Unpacker u(fresh(), 1000);
        CHECK(!u.add("not gzip at all", 15) && !u.problem().empty());
    }
    std::puts("PASS PK-03 '..', an absolute name, links, devices, more than was said, and what is no package are refused, and nothing is laid beside");

    CHECK(isServer("https://maps.example/x") && isServer("http://127.0.0.1:81") && isServer("http://10.0.2.2:8000/maps") && isServer("http://[::1]:9") && isServer("http://192.168.7.1"));
    for (const char* bad : {"http://maps.example", "http://192.0.2.1", "http://172.32.0.1", "http://10.0.2.2.example", "ftp://10.0.0.1", "https://a@b", "file:///x", "", "http://127.0.0.1:81/a b"}) CHECK(!isServer(bad));
    Index i;
    const std::string sum(64, 'a'), good = R"({"schema": 1, "number": 3, "valid_until": "2030-01-01", "hosts": ["h.example"], "maps": [{"region": "town", "name": "Town", "version": "2026-01-01", "size": 5, "unpacked": 9, "file": "t.ivxmap", "sha256": ")" + sum + R"(", "attribution": "x"}]})";
    CHECK(parse(good, i) && i.number == 3 && i.maps.size() == 1 && i.find("town")->unpacked == 9 && !i.find("x"));
    const auto with = [&](const std::string& a, const std::string& b) { std::string s = good; s.replace(s.find(a), a.size(), b); return parse(s, i); };
    CHECK(!with("\"schema\": 1", "\"schema\": 2") && !with("town", "../town") && !with("2026-01-01", "1/..") && !with("t.ivxmap", "../t") && !with(sum, "ab") && !with("\"size\": 5", "\"size\": -5") && !with("\"size\": 5", "\"size\": \"5\""));
    CHECK(!with("\"file\"", "\"url\": \"http://10.0.0.1/x\", \"file\"") && with("\"file\"", "\"url\": \"https://h.example/x\", \"file\"") && !parse("", i) && !parse("[]", i) && i.number == 3);
    std::string entry = good.substr(good.find("[{") + 1), whole = good;     // the searches alone: the same, and what they fit
    entry = entry.substr(0, entry.find("}") );
    whole.insert(whole.rfind('}'), ", \"searches\": [" + entry + ", \"fits\": [\"2026-01-01\"]}]");
    CHECK(parse(whole, i) && i.maps.size() == 1 && i.searches.size() == 1 && i.maps[0].fits.empty() && i.find("town", true)->fits == std::vector<std::string>{"2026-01-01"});
    for (const char* bad : {"[]", "\"2026-01-01\"", "[1]", "[\"\"]", "[\"../x\"]"}) {
        std::string s = whole;
        CHECK(!parse(s.replace(s.find("[\"2026-01-01\"]"), 14, bad), i));
    }
    CHECK(parse(good, i) && i.searches.empty());
    std::puts("PASS PK-04 the server's address and the list are taken in their one form alone");
    return 0;
}
