// The places that are kept, in the plugin's own folder: saved ones, and where somebody was guided to. None of it in any log.
#pragma once

#include "system/navigation/navigation.pb.h"

#include <string>
#include <vector>

namespace system_navigation {

// A place as one line, and back; its id is of where it is. False: it is none.
std::string written(const system_navigation_NavPlace& place);
bool read(const std::string& line, system_navigation_NavPlace& place);

class KeptPlaces {
public:
    static constexpr size_t Most = 12;                               // of each kind
    struct Kept { system_navigation_NavPlace place; bool saved; };

    explicit KeptPlaces(std::string file);                               // reads it; one that cannot be read is put aside
    const std::vector<Kept>& all() const { return m_all; }           // the saved ones first, the newest first
    const Kept* find(const system_navigation_NavPlace& place) const; // by where it is: a search numbers its results anew
    const Kept* find(const std::string& id) const;
    void went(const system_navigation_NavPlace& to);
    bool save(const system_navigation_NavPlace& place, bool saved);  // false: there are enough
    bool forget(const std::string& id);                              // false: none has it
    bool forgetHistory();
    bool written() const { return m_written; }                       // else they are gone with the process

private:
    void put(Kept one);
    void write();
    std::string m_file;
    std::vector<Kept> m_all;
    bool m_written = true;
};

// The places that a person gave a name to by voice ("home"), and the two that it guided to last. In a file of its own beside the other: a plugin from
// before 0.4.0 reads that one as it always did.
class NamedPlaces {
public:
    static constexpr size_t Most = 12;
    struct Named { std::string name; system_navigation_NavPlace place; };

    explicit NamedPlaces(std::string file);
    // One name however it is said: "my home", "acasă" and "zuhause" are "home", and "last" is what it guided to last.
    static std::string called(const std::string& said);
    const std::vector<Named>& all() const { return m_all; }
    const Named* find(const std::string& called) const;
    const system_navigation_NavPlace* last(const system_navigation_NavPlace* besides) const;     // but not that one
    bool save(const std::string& called, const system_navigation_NavPlace& place);               // false: there are enough
    bool drop(const std::string& called);                            // false: there is none
    void forget(const std::string& id);                              // everything of the place with this id
    void forgetLast();
    void went(const system_navigation_NavPlace& to);
    bool written() const { return m_written; }

private:
    void write();
    std::string m_file;
    std::vector<Named> m_all, m_last;                                // the last first
    bool m_written = true;
};

}  // namespace system_navigation
