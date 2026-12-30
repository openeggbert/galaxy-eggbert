#pragma once

#include <GalaxyEggbert/Net/LanProtocol.hpp>

#include <functional>
#include <memory>
#include <string>
#include <vector>

// Games on the local network finding each other. A player who looks for one asks everybody at once
// (a broadcast on kSearchPort); every host answers what its game is.
namespace GalaxyEggbert::Net::Lan
{
    struct FoundGame
    {
        Announce announce;
        std::string address; // of its host, as it answered
    };

    // One search. It lasts 150 ms and does not hold anything up: call Update() once a frame.
    class Search
    {
    public:
        // Asks. @p extraAddress ("host" or "host:port", empty: none) is asked too, for a host the
        // broadcast does not reach. Throws std::runtime_error when there is no network.
        explicit Search(const std::string& extraAddress);
        ~Search();
        Search(const Search&) = delete;
        Search& operator=(const Search&) = delete;

        // Collects the answers; true once the time is up.
        bool Update();
        [[nodiscard]] const std::vector<FoundGame>& Found() const noexcept { return found_; }

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
        std::vector<FoundGame> found_;
    };

    // Answers the searches while this machine hosts a game.
    class Beacon
    {
    public:
        // @p describe says what the game is just now. Throws std::runtime_error when kSearchPort
        // cannot be used.
        explicit Beacon(std::function<Announce()> describe);
        ~Beacon();
        Beacon(const Beacon&) = delete;
        Beacon& operator=(const Beacon&) = delete;

        void Update(); // once a frame

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
    };
}
