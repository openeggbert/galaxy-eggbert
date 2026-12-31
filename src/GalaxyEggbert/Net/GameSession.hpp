#pragma once

#include <GalaxyEggbert/Net/LanProtocol.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace GalaxyEggbert::Net
{
    // The players of one network game, whatever connects their machines: a local network (LanSession.hpp)
    // or a server on the internet (OnlineSession.hpp).
    //
    // One machine is the host. The others are connected to it only; what they tell each other goes
    // through it. Every player has a number.
    class GameSession
    {
    public:
        struct Received
        {
            std::uint8_t sender = 0;
            Lan::Bytes bytes;
        };
        enum class End
        {
            HostLeft,       // or the connection to it was lost
            RemovedByHost,
            SignedOut,      // the server no longer knows this player
            NetworkFailed,  // this machine's own
        };

        // Leaves the game.
        virtual ~GameSession();
        GameSession(const GameSession&) = delete;
        GameSession& operator=(const GameSession&) = delete;

        // Once a frame: sends what waits and collects what has come.
        virtual void Update() = 0;

        // The host only: a match has begun, or everyone is in the lobby again.
        virtual void SetState(Lan::State state) = 0;

        // To every other player, at the next Update(). Reliable: it arrives, and in the order sent.
        // Otherwise it may be lost, or overtaken by a later one.
        void Send(const Lan::Bytes& bytes, bool reliable);

        [[nodiscard]] bool IsHost() const noexcept { return isHost_; }
        [[nodiscard]] std::uint8_t LocalId() const noexcept { return localId_; }
        [[nodiscard]] std::uint8_t HostId() const noexcept { return hostId_; }
        [[nodiscard]] const std::vector<Lan::Player>& Players() const noexcept { return players_; } // this one among them

        // What has happened since the last call. The first TakeJoined() gives everyone already there,
        // this player too.
        [[nodiscard]] std::vector<Lan::Player> TakeJoined();
        [[nodiscard]] std::vector<std::uint8_t> TakeLeft();
        [[nodiscard]] std::vector<Received> TakeReceived();
        // The game is over for this player: leave it (nothing more comes or goes).
        [[nodiscard]] std::optional<End> Ended() const noexcept { return ended_; }

        // A bad network, for tests: of what this machine's player sends, the share @p loss (0-1) of
        // the packets that may be lost is lost, and every packet is @p latencyMilliseconds late, give
        // or take.
        void SimulateBadNetwork(double loss, double latencyMilliseconds);

    protected:
        GameSession();

        // Hands @p packet over to the connection that leads to @p receiver; nothing when there is none.
        virtual void Transmit(std::uint8_t receiver, const Lan::Bytes& packet, bool reliable) = 0;
        // What the simulated bad network has held back: what is due by now, or everything.
        void TransmitDelayed(bool everything = false);

        void AddPlayer(Lan::Player player);
        void RemovePlayer(std::uint8_t id);
        [[nodiscard]] bool Knows(std::uint8_t id) const;
        void AddReceived(std::uint8_t sender, Lan::Bytes bytes);

        bool isHost_ = false;
        std::uint8_t localId_ = 0;
        std::uint8_t hostId_ = 0;
        std::optional<End> ended_;

    private:
        class BadNetwork;

        std::vector<Lan::Player> players_;
        std::vector<Lan::Player> joined_;
        std::vector<std::uint8_t> left_;
        std::vector<Received> received_;
        std::unique_ptr<BadNetwork> badNetwork_;
    };
}
