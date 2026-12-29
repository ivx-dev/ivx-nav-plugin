// A region's package (maps/package.py): a tar of plain files, cut in blocks, each a gzip member of its own. It is unpacked while it comes, so
// that nothing is on the disk twice, and can be continued from any block. It is not trusted: what it is to be written is checked here.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace system_navigation {

class Sha256 {
public:
    void add(const void* data, size_t size);
    std::string hex() const;                          // of all that came until now
    std::string kept() const;                         // where it is, as one word; and back. False: it is none
    bool restore(const std::string& kept);

private:
    void block(const uint8_t* p);
    uint32_t m_h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    uint64_t m_size = 0;
    uint8_t m_rest[64] = {};
};

// A name in a package or in its list of sums, without its "./"; empty: one that is refused (absolute, "..", a sign that no name needs).
std::string safeName(std::string name);

class Unpacker {
public:
    // Into `folder`, which is there. `most`: bytes of its files, as the index says; one more is refused.
    Unpacker(std::string folder, uint64_t most);
    ~Unpacker();
    Unpacker(const Unpacker&) = delete;

    bool add(const char* data, size_t size);          // false: problem() says why, and `full()` if it is only the disk
    bool finished() const;                            // at the archive's own end, and the last block's
    uint64_t unpacked() const { return m_unpacked; }
    const std::string& problem() const { return m_problem; }
    bool full() const { return m_full; }
    std::string sum() const { return m_sum.hex(); }   // of the package's bytes until now

    // Everything until the last block's end is written to the disk, for good: what `resume` of another start needs. Empty: nothing yet.
    std::string mark();
    bool resume(const std::string& mark);
    uint64_t taken() const { return m_taken; }        // bytes of the package: where it goes on after resume()

private:
    struct Zip;
    bool no(const std::string& why);
    bool tar(const char* data, size_t size);
    bool header();
    bool open(const std::string& name, bool anew);
    bool above(const std::string& name);
    void close();

    const std::string m_folder;
    const uint64_t m_most;
    std::unique_ptr<Zip> m_zip;
    Sha256 m_sum;
    std::string m_problem, m_mark, m_name;            // m_name: the file that is being written, m_in bytes of it, m_left to come
    bool m_full = false, m_between = true;            // m_between: at a block's end
    char m_head[512];
    size_t m_heads = 0;
    int m_file = -1, m_zeros = 0;
    uint64_t m_left = 0, m_in = 0, m_pad = 0, m_unpacked = 0, m_taken = 0, m_out = 0;
};

// Every file of `folder` is in its SHA256SUMS and is what that says, and the files that a map (`part`: a search alone) needs are there; empty, else why not.
std::string wrongIn(const std::string& folder, const std::function<bool()>& given_up, bool part = false);

}  // namespace system_navigation
