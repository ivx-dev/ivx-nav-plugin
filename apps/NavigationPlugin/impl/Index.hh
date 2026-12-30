// The maps that can be loaded: what the ground station's depot says of them (theia-depot, docs/depot.md), whose word is nobody's signature, and then for each a small
// file signed by the fleet's release key; or, for a car whose station has no depot yet, one signed list of all (ivx-hmi market/README.md). Whose a file
// is says Mender's own tool, against the keys of the car's security zone; no code here looks at a signature.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace system_navigation {

struct Offer {
    std::string region, name, version, file, url, sha256, attribution;   // url: where it is; empty: `file`, beside the list
    uint64_t size = 0, unpacked = 0;
    std::vector<std::string> fits;                                       // of a search part: the versions of the region's map that it is for. Of a map: none
    bool part() const { return !fits.empty(); }
    std::string name_there() const { return region + (part() ? "-search" : ""); }     // in the depot
    std::string signed_there() const;                                    // its small signed file there, without ".mender"
    bool same(const Offer& o) const;                                     // the same package: all but the words for a person
};
struct Index {
    bool depot = false;                                                  // of the depot: without a day or hosts, and nothing of it is signed yet
    uint64_t number = 0;                                                 // 0: there is none
    std::string valid_until;                                             // YYYY-MM-DD
    std::vector<std::string> hosts;                                      // where a package's address may send the car on to
    std::vector<Offer> maps, searches;                                   // searches: the search alone, for a map that is there (a plugin from before 0.4.1 does not read them)
    const Offer* find(const std::string& region, bool part = false) const;
};
struct Market { std::string server, ca; };                               // server: without its last '/'; empty: none is named

bool isRegion(const std::string& word);
bool isVersion(const std::string& word);
// https://, or http:// to this machine or an address of a private network (a server at a workstation): what it gives is signed.
bool isServer(const std::string& address);

Market market(const std::string& file);                                  // {"server": ..., "ca": ...}, as /etc/ivx/marketplace.json
bool parse(const std::string& json, Index& index, bool one_alone = false);   // schema 1, whole: one wrong entry and it is none. one: schema 2, a small signed file's one map or search
bool catalogue(const std::string& json, Index& index);                   // the depot's: a wrong entry is passed over; of each the newest
// The list in the artifact `file`; `trust`: the folder of release.pem and spare.pem; `tool`: mender-artifact; `work`: an empty folder. Empty: it is not
// this fleet's, or not such a list. `called`: the name that it has to have; empty: a list's.
std::string opened(const std::string& file, const std::string& trust, const std::string& tool, const std::string& work, const std::string& called = "");
std::string today();                                                     // YYYY-MM-DD, by the car's clock, UTC

}  // namespace system_navigation
