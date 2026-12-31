// The network game where there is none: on the web, in place of LanSearch.cpp and LanSession.cpp.
// The menu does not offer Multiplayer there (Available()), so nothing of this is ever reached.

#include <GalaxyEggbert/Net/LanSearch.hpp>
#include <GalaxyEggbert/Net/LanSession.hpp>

#include <stdexcept>

namespace GalaxyEggbert::Net::Lan
{
    namespace
    {
        [[noreturn]] void Unavailable() { throw std::runtime_error("This version has no network game."); }
    }

    bool Available() noexcept { return false; }

    struct Search::Impl {};
    Search::Search(const std::string&) { Unavailable(); }
    Search::~Search() = default;
    bool Search::Update() { return true; }

    struct Beacon::Impl {};
    Beacon::Beacon(std::function<Announce()>) { Unavailable(); }
    Beacon::~Beacon() = default;
    void Beacon::Update() {}

    std::unique_ptr<Session> Session::Host(const std::string&, const Properties&, int, std::uint16_t) { Unavailable(); }
    std::unique_ptr<Session> Session::Join(const std::string&, const FoundGame&) { Unavailable(); }
}
