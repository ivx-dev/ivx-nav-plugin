// The list of maps that can be loaded: an artifact signed by the fleet's release key, as the marketplace's listing (ivx-hmi market/README.md). Whose it
// is says Mender's own tool, against the keys of the car's security zone; no code here looks at a signature.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace system_navigation {

struct Offer {
    std::string region, name, version, file, url, sha256, attribution;   // url: where it is; empty: `file`, beside the list
    uint64_t size = 0, unpacked = 0;
};
struct Index {
    uint64_t number = 0;                                                 // 0: there is none
    std::string valid_until;                                             // YYYY-MM-DD
    std::vector<std::string> hosts;                                      // where a package's address may send the car on to
    std::vector<Offer> maps;
    const Offer* find(const std::string& region) const;
};
struct Market { std::string server, ca; };                               // server: without its last '/'; empty: none is named

bool isRegion(const std::string& word);
bool isVersion(const std::string& word);
// https://, or http:// to this machine or an address of a private network (a server at a workstation): what it gives is signed.
bool isServer(const std::string& address);

Market market(const std::string& file);                                  // {"server": ..., "ca": ...}, as /etc/ivx/marketplace.json
bool parse(const std::string& json, Index& index);                       // schema 1, whole: one wrong entry and it is none
// The list in the artifact `file`; `trust`: the folder of release.pem and spare.pem; `tool`: mender-artifact; `work`: an empty folder. Empty: it is not
// this fleet's, or not such a list.
std::string opened(const std::string& file, const std::string& trust, const std::string& tool, const std::string& work);
std::string today();                                                     // YYYY-MM-DD, by the car's clock, UTC

}  // namespace system_navigation
