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

    struct Session::Impl
    {
        std::vector<Player> players;
    };
    Session::Session(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
    std::unique_ptr<Session> Session::Host(const std::string&, const Properties&, int, std::uint16_t) { Unavailable(); }
    std::unique_ptr<Session> Session::Join(const std::string&, const FoundGame&) { Unavailable(); }
    Session::~Session() = default;
    void Session::Update() {}
    void Session::Send(const Bytes&, bool) {}
    void Session::SetState(State) {}
    std::uint16_t Session::Port() const noexcept { return 0; }
    bool Session::IsHost() const noexcept { return false; }
    std::uint8_t Session::LocalId() const noexcept { return 0; }
    std::uint8_t Session::HostId() const noexcept { return 0; }
    const std::vector<Player>& Session::Players() const noexcept { return impl_->players; }
    std::vector<Player> Session::TakeJoined() { return {}; }
    std::vector<std::uint8_t> Session::TakeLeft() { return {}; }
    std::vector<Session::Received> Session::TakeReceived() { return {}; }
    std::optional<Session::End> Session::Ended() const noexcept { return std::nullopt; }
    void Session::SimulateBadNetwork(double, double) {}
}
