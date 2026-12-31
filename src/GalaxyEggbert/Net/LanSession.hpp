#pragma once

#include <GalaxyEggbert/Net/GameSession.hpp>
#include <GalaxyEggbert/Net/LanSearch.hpp>

#include <cstdint>
#include <memory>
#include <string>

// A network game whose machines reach each other directly: on a local network, or by the host's address.
namespace GalaxyEggbert::Net::Lan
{
    // Whether this version can play over a network. The web's cannot: a browser has no UDP
    // (LanUnavailable.cpp stands there for LanSearch.cpp and LanSession.cpp).
    [[nodiscard]] bool Available() noexcept;

    // The players' numbers are given by the host, which is number 0 itself. Leaving takes 150 ms at most:
    // what was sent last still goes out.
    class Session : public GameSession
    {
    public:
        // A new game with this player alone in it, on @p port (0: any free one). It is found by
        // others (LanSearch.hpp) from the first Update(). Throws std::runtime_error.
        [[nodiscard]] static std::unique_ptr<Session> Host(const std::string& name, const Properties& properties,
                                                           int mostPlayers, std::uint16_t port);
        // Into a game found. Waits for the host's answer, 5 seconds at most (on a local network some
        // milliseconds). Throws std::runtime_error, its text for the player, when it does not work out.
        [[nodiscard]] static std::unique_ptr<Session> Join(const std::string& name, const FoundGame& found);

        [[nodiscard]] virtual std::uint16_t Port() const noexcept = 0; // this machine's, of the game
    };
}
