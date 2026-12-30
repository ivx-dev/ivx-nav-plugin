// The ground station's depot, asked by a program of the car's that has its token (ivx-hmi market/README.md, `ivx-plugind --assets map`), over a socket that
// is this plugin's user's alone. It gives what there is, and links to load it, each for ten minutes.
#pragma once

#include <functional>
#include <string>

namespace system_navigation {

class Depot {
public:
    enum class Is { Good, None, NotReached, NotThere };                   // None: this car, or its station, has no depot (yet)
    struct Said {
        Is is = Is::NotReached;
        std::string text;                                                 // the catalogue, as JSON; or a link
        std::string ca;                                                   // of a link: certificates in PEM, and then these alone count for it
    };
    explicit Depot(std::string socket) : m_socket(std::move(socket)) {}
    // `given_up` is asked again and again meanwhile: it may last a minute and a half.
    Said catalogue(const std::function<bool()>& given_up) const;
    Said link(const std::string& name, const std::string& version, const std::string& file, const std::function<bool()>& given_up) const;

private:
    Said ask(const std::string& line, const std::function<bool()>& given_up) const;
    const std::string m_socket;
};

}  // namespace system_navigation
