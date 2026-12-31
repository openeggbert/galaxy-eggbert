#include <GalaxyEggbert/Net/GameSession.hpp>

#include <GalaxyEggbert/Net/NetProtocol.hpp>

#include <algorithm>
#include <chrono>
#include <deque>
#include <map>
#include <random>
#include <utility>

namespace GalaxyEggbert::Net
{
    // Which packets of a bad network are lost, and when the others go out.
    class GameSession::BadNetwork
    {
    public:
        using Clock = std::chrono::steady_clock;

        struct Packet
        {
            std::uint8_t receiver = 0;
            Lan::Bytes bytes;
            bool reliable = true;
        };

        BadNetwork(double loss, double latencyMilliseconds)
            : loss_(std::clamp(loss, 0.0, 1.0)), latency_(std::max(latencyMilliseconds, 0.0))
        {
        }

        [[nodiscard]] bool Loses(bool reliable)
        {
            return !reliable && loss_ > 0.0 && std::uniform_real_distribution<>(0.0, 1.0)(random_) <= loss_;
        }

        [[nodiscard]] bool Delays() const { return latency_ > 0.0; }

        void Hold(Packet packet)
        {
            const double late = std::normal_distribution<>(latency_, latency_ / 4.0)(random_);
            const std::chrono::duration<double, std::milli> wait(std::clamp(late, 0.0, 2.0 * latency_));
            const auto time = Clock::now() + std::chrono::duration_cast<Clock::duration>(wait);
            if (packet.reliable)
            {
                inOrder_.emplace_back(time, std::move(packet)); // never before the one sent earlier
            }
            else
            {
                loose_.emplace(time, std::move(packet));
            }
        }

        // The packets whose time has come by @p now.
        [[nodiscard]] std::vector<Packet> Due(Clock::time_point now)
        {
            std::vector<Packet> due;
            while (!loose_.empty() && loose_.begin()->first <= now)
            {
                due.push_back(std::move(loose_.begin()->second));
                loose_.erase(loose_.begin());
            }
            while (!inOrder_.empty() && inOrder_.front().first <= now)
            {
                due.push_back(std::move(inOrder_.front().second));
                inOrder_.pop_front();
            }
            return due;
        }

    private:
        double loss_;
        double latency_;
        std::mt19937 random_{std::random_device{}()};
        std::multimap<Clock::time_point, Packet> loose_;
        std::deque<std::pair<Clock::time_point, Packet>> inOrder_;
    };

    GameSession::GameSession() = default;
    GameSession::~GameSession() = default;

    void GameSession::Send(const Lan::Bytes& bytes, bool reliable)
    {
        for (const Lan::Player& player : players_)
        {
            if (player.id == localId_ || (badNetwork_ != nullptr && badNetwork_->Loses(reliable)))
            {
                continue;
            }
            Lan::Bytes packet = Encode(Lan::GameData{localId_, player.id, reliable, bytes});
            if (badNetwork_ != nullptr && badNetwork_->Delays())
            {
                badNetwork_->Hold({player.id, std::move(packet), reliable});
            }
            else
            {
                Transmit(player.id, packet, reliable);
            }
        }
    }

    void GameSession::TransmitDelayed(bool everything)
    {
        if (badNetwork_ == nullptr)
        {
            return;
        }
        const auto until = everything ? BadNetwork::Clock::time_point::max() : BadNetwork::Clock::now();
        for (const BadNetwork::Packet& packet : badNetwork_->Due(until))
        {
            Transmit(packet.receiver, packet.bytes, packet.reliable);
        }
    }

    void GameSession::SimulateBadNetwork(double loss, double latencyMilliseconds)
    {
        badNetwork_ = std::make_unique<BadNetwork>(loss, latencyMilliseconds);
    }

    bool GameSession::Knows(std::uint8_t id) const
    {
        return std::ranges::contains(players_, id, &Lan::Player::id);
    }

    void GameSession::AddPlayer(Lan::Player player)
    {
        player.name = CleanText(player.name, kMaxName);
        players_.push_back(player);
        joined_.push_back(std::move(player));
    }

    void GameSession::RemovePlayer(std::uint8_t id)
    {
        if (std::erase_if(players_, [id](const Lan::Player& player) { return player.id == id; }) > 0)
        {
            left_.push_back(id);
        }
    }

    void GameSession::AddReceived(std::uint8_t sender, Lan::Bytes bytes)
    {
        received_.push_back({sender, std::move(bytes)});
    }

    std::vector<Lan::Player> GameSession::TakeJoined() { return std::exchange(joined_, {}); }
    std::vector<std::uint8_t> GameSession::TakeLeft() { return std::exchange(left_, {}); }
    std::vector<GameSession::Received> GameSession::TakeReceived() { return std::exchange(received_, {}); }
}
