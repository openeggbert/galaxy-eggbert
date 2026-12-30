#pragma once

#include <GalaxyEggbert/Net/LanProtocol.hpp>
#include <GalaxyEggbert/Net/LanSearch.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// The players of one network game and the connections between their machines.
//
// One machine is the host. The others are connected to it only; what they tell each other goes
// through it. Every player has a number, given by the host, which is number 0 itself.
namespace GalaxyEggbert::Net::Lan
{
    // Whether this version can play over a network. The web's cannot: a browser has no UDP
    // (LanUnavailable.cpp stands there for LanSearch.cpp and LanSession.cpp).
    [[nodiscard]] bool Available() noexcept;

    class Session
    {
    public:
        struct Received
        {
            std::uint8_t sender = 0;
            Bytes bytes;
        };
        enum class End
        {
            HostLeft,       // or the connection to it was lost
            RemovedByHost,
            NetworkFailed,  // this machine's own
        };

        // A new game with this player alone in it, on @p port (0: any free one). It is found by
        // others (LanSearch.hpp) from the first Update(). Throws std::runtime_error.
        [[nodiscard]] static std::unique_ptr<Session> Host(const std::string& name, const Properties& properties,
                                                           int mostPlayers, std::uint16_t port);
        // Into a game found. Waits for the host's answer, 5 seconds at most (on a local network some
        // milliseconds). Throws std::runtime_error, its text for the player, when it does not work out.
        [[nodiscard]] static std::unique_ptr<Session> Join(const std::string& name, const FoundGame& found);

        // Leaves the game. What was sent last still goes out: 150 ms at most.
        ~Session();
        Session(const Session&) = delete;
        Session& operator=(const Session&) = delete;

        // Once a frame: sends what waits and collects what has come.
        void Update();

        // To every other player, at the next Update(). Reliable: it arrives, and in the order sent.
        // Otherwise it may be lost, or overtaken by a later one.
        void Send(const Bytes& bytes, bool reliable);

        // The host only: a match has begun, or everyone is in the lobby again.
        void SetState(State state);

        [[nodiscard]] std::uint16_t Port() const noexcept; // this machine's, of the game
        [[nodiscard]] bool IsHost() const noexcept;
        [[nodiscard]] std::uint8_t LocalId() const noexcept;
        [[nodiscard]] std::uint8_t HostId() const noexcept;
        [[nodiscard]] const std::vector<Player>& Players() const noexcept; // this one among them

        // What has happened since the last call. The first TakeJoined() gives everyone already there,
        // this player too.
        [[nodiscard]] std::vector<Player> TakeJoined();
        [[nodiscard]] std::vector<std::uint8_t> TakeLeft();
        [[nodiscard]] std::vector<Received> TakeReceived();
        // The game is over for this player: leave it (nothing more comes or goes).
        [[nodiscard]] std::optional<End> Ended() const noexcept;

        // A bad network, for tests: of what this machine's player sends, the share @p loss (0-1) of
        // the packets that may be lost is lost, and every packet is @p latencyMilliseconds late, give
        // or take.
        void SimulateBadNetwork(double loss, double latencyMilliseconds);

    private:
        struct Impl;
        explicit Session(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> impl_;
    };
}
