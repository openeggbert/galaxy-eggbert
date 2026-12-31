#pragma once

#include <GalaxyEggbert/Net/GameSession.hpp>
#include <GalaxyEggbert/Net/ServerClient.hpp>

#include <memory>
#include <string>

namespace GalaxyEggbert::Net
{
    // A network game through a server on the internet. The server knows who is in it and carries what the
    // players send each other (Server::RelayLink); no router has to be set up for it. Their numbers are
    // the server's: 1 is whoever made the game.
    //
    // Entering takes several answers of the server. It goes on during Update(): the game can be played
    // once GetStage() says Open. @p client has to live longer than the game.
    class OnlineSession : public GameSession
    {
    public:
        // A new game with this player alone in it.
        [[nodiscard]] static std::unique_ptr<OnlineSession> Host(Server::Client& client, const Lan::Properties& properties,
                                                                 int mostPlayers);
        // Into the game @p id (Server::Game::id).
        [[nodiscard]] static std::unique_ptr<OnlineSession> Join(Server::Client& client, const std::string& id);

        enum class Stage
        {
            Opening,
            Open,
            Failed, // it never came to be; Failure() says why
        };
        [[nodiscard]] virtual Stage GetStage() const noexcept = 0;
        [[nodiscard]] virtual const std::string& Failure() const noexcept = 0; // a Server::Error's code
    };
}
