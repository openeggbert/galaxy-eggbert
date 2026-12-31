#pragma once

#include <GalaxyEggbert/Net/LanSearch.hpp>
#include <GalaxyEggbert/Net/LanSession.hpp>
#include <GalaxyEggbert/Net/NetProtocol.hpp>
#include <GalaxyEggbert/Net/OnlineSession.hpp>
#include <GalaxyEggbert/Net/ServerClient.hpp>

#include <cstdint>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace GalaxyEggbert::App
{
    // The network game as the menus and the match see it (plans/plan_gemultiplayer.md §7.1): the games
    // on the local network or at a server on the internet, one of them hosted or joined, and Net::Message
    // sent to everyone in it. Only games of the same protocol version and the same multiplayer worlds are
    // listed. The connections themselves are Net/LanSession.hpp's and Net/OnlineSession.hpp's. Nothing
    // here throws: what went wrong is LastError(), in the player's language.
    class NetSession
    {
    public:
        struct FoundSession
        {
            std::string host;
            int players = 0;
            int world = 1;
        };
        struct Received
        {
            std::uint8_t sender = 0;
            Net::Message message;
        };

        // The name the others see; false when this version has no network game. Signed in at a server,
        // it is the account's.
        bool SignIn(const std::string& name);
        [[nodiscard]] const std::string& LocalName() const noexcept { return name_; }

        // Internet play through a server (Q-022, docs/handbook/10-server.md). The server is set once, before
        // the first game; another one is for the game's next start. False when @p endpoint
        // ("https://host:port/cna/v1") is not one; empty: none.
        bool SetServer(const std::string& endpoint);
        [[nodiscard]] static bool ServerSupport() noexcept { return Net::Server::Available(); }
        [[nodiscard]] bool Online() const noexcept { return client_ != nullptr; } // there is a server
        enum class ServerState : std::uint8_t { SignedOut, SigningIn, SignedIn };
        [[nodiscard]] ServerState AtServer() const;
        void SignInAtServer(const std::string& account, const std::string& password);
        // As the one who was signed in last; signed out again, with no failure, when that is not known.
        void SignInAgain();
        struct SignInFailure
        {
            std::string text;    // empty: nothing went wrong
            bool reached = true; // the server has answered: another password may do
        };
        [[nodiscard]] SignInFailure TakeSignInFailure(); // why he is not signed in; once
        // The server's games are searched and made, not the local network's. Only while signed in there.
        [[nodiscard]] bool Internet() const noexcept { return internet_; }
        void SetInternet(bool internet);

        // Looking for games: in the background, the results when it is done.
        void BeginFind(std::uint64_t contentHash);
        [[nodiscard]] bool Finding() const noexcept { return search_ != nullptr || answer_.valid(); }
        [[nodiscard]] const std::vector<FoundSession>& Found() const noexcept { return found_; }
        // Why the server's games could not be listed; empty when they were.
        [[nodiscard]] const std::string& SearchError() const noexcept { return searchError_; }

        // False when it does not work out (LastError()). A game at the server takes a moment longer: it is
        // Opening() for some Update()s, then it is Active(), or not and LastError() says why.
        bool Host(std::uint64_t contentHash, int world);
        bool Join(int foundIndex);
        [[nodiscard]] bool Opening() const noexcept { return opening_ != nullptr; }
        void Leave();
        // The host's match begins, and everyone is back in the lobby. One whose connection dropped may
        // come back into the match (Q-022): the game stays listed.
        void StartGame();
        void EndGame();
        // A host searched at @p address too (a name or an IPv4 address, ":port" optional), beyond the
        // local network's broadcast: over the internet or a virtual network. Empty: the local network
        // only. False when the address is not one (LastError() says why).
        bool SetSearchAddress(const std::string& address);
        // The host's game port, fixed so that a router can forward it (with the search's, 61190).
        static constexpr std::uint16_t kHostPort = 61191;
        [[nodiscard]] bool Active() const noexcept { return session_ != nullptr; }
        [[nodiscard]] bool IsHost() const { return session_ != nullptr && session_->IsHost(); }
        // This player's number and the host's (0 with no game).
        [[nodiscard]] std::uint8_t LocalId() const { return session_ != nullptr ? session_->LocalId() : 0; }
        [[nodiscard]] std::uint8_t HostId() const { return session_ != nullptr ? session_->HostId() : 0; }
        [[nodiscard]] static bool Available() noexcept { return Net::Lan::Available(); }

        // Once a frame: services the connection and collects what arrived and who came or went.
        void Update();
        // False when there is no game to send it in.
        bool Send(const Net::Message& message);
        [[nodiscard]] std::vector<Received> TakeReceived() { return std::exchange(received_, {}); }
        // Players who joined (number, name) and left since the last call; why the game ended, once.
        [[nodiscard]] std::vector<std::pair<std::uint8_t, std::string>> TakeJoined();
        [[nodiscard]] std::vector<std::uint8_t> TakeLeft();
        [[nodiscard]] bool TakeEnded(std::string& reason);
        [[nodiscard]] std::string NameOf(std::uint8_t id) const;

        // Packets that are not a message of this game: counted, never applied.
        [[nodiscard]] int Rejected() const noexcept { return rejected_; }
        [[nodiscard]] const std::string& LastError() const noexcept { return error_; }

    private:
        void Fail(std::string text); // LastError(), and into the log
        void FinishFind();
        void StopFinding();
        void FinishOpening();
        void Enter(std::unique_ptr<Net::GameSession> session);

        std::string name_;
        std::unique_ptr<Net::Server::Client> client_; // before the games there, which use it
        bool internet_ = false;
        std::string searchAddress_;
        std::string error_;

        std::unique_ptr<Net::Lan::Search> search_;
        std::future<std::vector<Net::Server::Game>> answer_; // the same at the server
        Net::Lan::Properties wanted_;                        // what a game found must be
        std::vector<FoundSession> found_;
        std::vector<Net::Lan::FoundGame> games_; // the last search's, as found_ lists them: these,
        std::vector<std::string> serverGames_;   // or these
        std::string searchError_;
        std::size_t lastFoundCount_ = 0;

        std::unique_ptr<Net::OnlineSession> opening_;
        const char* openingError_ = ""; // what LastError() is when it does not open
        std::unique_ptr<Net::GameSession> session_;
        bool endTold_ = false;
        std::vector<Received> received_;
        int rejected_ = 0;
    };
}
