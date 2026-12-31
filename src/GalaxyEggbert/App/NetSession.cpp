#include <GalaxyEggbert/App/NetSession.hpp>

#include <GalaxyEggbert/Game/Localization.hpp>
#include <GalaxyEggbert/Game/UserFolder.hpp>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <iostream>

namespace GalaxyEggbert::App
{
    namespace
    {
        namespace Lan = Net::Lan;
        namespace Server = Net::Server;

        constexpr const char* kKeptSignIn = "server-signin"; // in the user folder (Net/KeptSignIn.hpp)

        // What a host tells about its game; for a search, what a game must be.
        Lan::Properties PropertiesOf(std::uint64_t contentHash)
        {
            Lan::Properties properties;
            properties[Lan::kVersionSlot] = static_cast<std::int32_t>(Net::kProtocolVersion);
            properties[Lan::kContentSlot] = static_cast<std::int32_t>(contentHash & 0x7fffffffULL);
            return properties;
        }

        const char* EndText(Net::GameSession::End end)
        {
            switch (end)
            {
            case Net::GameSession::End::HostLeft: return Game::TrMark("the host left");
            case Net::GameSession::End::RemovedByHost: return Game::TrMark("removed by the host");
            case Net::GameSession::End::SignedOut: return Game::TrMark("signed out");
            case Net::GameSession::End::NetworkFailed: break;
            }
            return Game::TrMark("the connection was lost");
        }

        // What went wrong at the server, by a Server::Error's code.
        std::string ServerErrorText(std::string_view code)
        {
            using Game::Tr;
            if (code == Server::kNoConnection || code == Server::kConnectionLost)
            {
                return std::string(Tr("the server does not answer"));
            }
            if (code == Server::kNotTrusted)
            {
                return std::string(Tr("the server's certificate is not valid"));
            }
            if (code == "AUTHENTICATION_FAILED")
            {
                return std::string(Tr("the server does not know this name and password"));
            }
            if (code == "UNAUTHENTICATED")
            {
                return std::string(Tr("signed out"));
            }
            if (code == "SESSION_FULL")
            {
                return std::string(Tr("the game is full"));
            }
            if (code == "NOT_FOUND")
            {
                return std::string(Tr("the game is over"));
            }
            if (code == "INVALID_STATE") // his game ended without a word: the server waits before it lets him go
            {
                return std::string(Tr("you are still in another game there: try again in a minute"));
            }
            if (code == "RATE_LIMITED")
            {
                return std::string(Tr("too many attempts: try again in a minute"));
            }
            return Game::TrFormat("the server refused: {0}", {std::string(code)});
        }

        // A number of a test's environment variable; 0 when it is not set.
        double TestNumber(const char* variable)
        {
            const char* text = std::getenv(variable);
            return text != nullptr ? std::atof(text) : 0.0;
        }
    }

    void NetSession::Fail(std::string text)
    {
        error_ = std::move(text);
        std::cout << "GalaxyEggbert: multiplayer: " << error_ << std::endl;
    }

    // --- Who plays --------------------------------------------------------------------------------
    bool NetSession::SignIn(const std::string& name)
    {
        if (!Available())
        {
            error_ = Game::Tr("this build has no network game");
            return false;
        }
        if (AtServer() == ServerState::SignedIn)
        {
            name_ = client_->Name();
            return true;
        }
        // In plain letters, as the released versions want it. The name in its own letters goes with the
        // game's Hello message.
        name_ = Net::AsciiText(name, Net::kMaxName);
        if (name_.empty())
        {
            name_ = "Player";
        }
        return true;
    }

    bool NetSession::SetServer(const std::string& endpoint)
    {
        if (endpoint.empty() || client_ != nullptr)
        {
            return true;
        }
        const auto address = Server::ParseAddress(endpoint);
        if (!ServerSupport() || !address)
        {
            error_ = "a host name or an IPv4 address, \":port\" optional";
            return false;
        }
        client_ = std::make_unique<Server::Client>(*address, Game::UserPath(kKeptSignIn));
        return true;
    }

    NetSession::ServerState NetSession::AtServer() const
    {
        switch (client_ != nullptr ? client_->GetState() : Server::Client::State::SignedOut)
        {
        case Server::Client::State::SignedIn: return ServerState::SignedIn;
        case Server::Client::State::SigningIn: return ServerState::SigningIn;
        case Server::Client::State::SignedOut: break;
        }
        return ServerState::SignedOut;
    }

    void NetSession::SignInAtServer(const std::string& account, const std::string& password)
    {
        if (client_ != nullptr)
        {
            client_->SignIn(account, password);
        }
    }

    void NetSession::SignInAgain()
    {
        if (client_ != nullptr)
        {
            client_->SignInAgain();
        }
    }

    NetSession::SignInFailure NetSession::TakeSignInFailure()
    {
        const std::string code = client_ != nullptr ? client_->TakeFailure() : std::string();
        if (code.empty())
        {
            return {};
        }
        Fail(Game::TrFormat("no sign-in: {0}", {ServerErrorText(code)}));
        return {error_, code != Server::kNoConnection && code != Server::kConnectionLost && code != Server::kNotTrusted &&
                            code != Server::kBadAnswer};
    }

    void NetSession::SetInternet(bool internet)
    {
        internet_ = internet && AtServer() == ServerState::SignedIn;
        searchError_.clear();
        StopFinding();
    }

    // --- Looking for games ------------------------------------------------------------------------
    void NetSession::StopFinding()
    {
        search_.reset();
        answer_ = {};
        games_.clear();
        serverGames_.clear();
        found_.clear();
    }

    void NetSession::BeginFind(std::uint64_t contentHash)
    {
        if (Finding())
        {
            return;
        }
        wanted_ = PropertiesOf(contentHash);
        if (internet_)
        {
            answer_ = client_->Find(wanted_);
            return;
        }
        try
        {
            search_ = std::make_unique<Lan::Search>(searchAddress_);
        }
        catch (const std::exception& failure)
        {
            Fail(Game::TrFormat("no search: {0}", {failure.what()}));
        }
    }

    void NetSession::FinishFind()
    {
        const auto fits = [this](int freePlaces, const Lan::Properties& properties) {
            return freePlaces > 0 && properties[Lan::kVersionSlot] == wanted_[Lan::kVersionSlot] &&
                   properties[Lan::kContentSlot] == wanted_[Lan::kContentSlot];
        };
        const auto list = [this](const std::string& host, int players, const Lan::Properties& properties) {
            found_.push_back({Net::CleanText(host, Net::kMaxName), players, properties[Lan::kWorldSlot].value_or(1)});
        };
        if (search_ != nullptr && search_->Update())
        {
            const std::vector<Lan::FoundGame> all = search_->Found();
            StopFinding();
            for (const Lan::FoundGame& game : all)
            {
                if (fits(game.announce.freePlaces, game.announce.properties))
                {
                    games_.push_back(game);
                    list(game.announce.host, game.announce.players, game.announce.properties);
                }
            }
        }
        else if (answer_.valid() && answer_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        {
            try
            {
                const std::vector<Server::Game> all = answer_.get();
                StopFinding();
                searchError_.clear();
                for (const Server::Game& game : all)
                {
                    if (fits(game.freePlaces, game.properties))
                    {
                        serverGames_.push_back(game.id);
                        list(game.host, game.players, game.properties);
                    }
                }
            }
            catch (const Server::Error& failure)
            {
                StopFinding();
                const bool again = !searchError_.empty(); // it is searched every few seconds: told once
                searchError_ = Game::TrFormat("search failed: {0}", {ServerErrorText(failure.Code())});
                if (!again)
                {
                    Fail(searchError_);
                }
                return;
            }
        }
        else
        {
            return;
        }
        if (found_.size() != lastFoundCount_)
        {
            lastFoundCount_ = found_.size();
            std::cout << "GalaxyEggbert: multiplayer: " << found_.size() << " games on the network." << std::endl;
        }
    }

    bool NetSession::SetSearchAddress(const std::string& address)
    {
        if (!address.empty() && !Lan::ParseAddress(address, Lan::kSearchPort))
        {
            error_ = "a host name or an IPv4 address, \":port\" optional";
            return false;
        }
        searchAddress_ = address;
        std::cout << "GalaxyEggbert: multiplayer: games searched "
                  << (address.empty() ? std::string("on the local network only") : "at " + address + " too") << "."
                  << std::endl;
        return true;
    }

    // --- In a game --------------------------------------------------------------------------------
    bool NetSession::Host(std::uint64_t contentHash, int world)
    {
        Leave();
        StopFinding();
        Lan::Properties properties = PropertiesOf(contentHash);
        properties[Lan::kWorldSlot] = world;
        if (internet_)
        {
            opening_ = Net::OnlineSession::Host(*client_, properties, Net::kMaxPlayers);
            openingError_ = Game::TrMark("the game could not be created: {0}");
            return true;
        }
        try
        {
            // The fixed port, so that a router can forward it to the host
            // (docs/handbook/09-multiplayer.md); with another program on it, any free one.
            try
            {
                Enter(Lan::Session::Host(name_, properties, Net::kMaxPlayers, kHostPort));
            }
            catch (const std::exception& failure)
            {
                std::cout << "GalaxyEggbert: multiplayer: port " << kHostPort << " busy (" << failure.what()
                          << "); another one." << std::endl;
                Enter(Lan::Session::Host(name_, properties, Net::kMaxPlayers, 0));
            }
        }
        catch (const std::exception& failure)
        {
            Fail(Game::TrFormat("the game could not be created: {0}", {failure.what()}));
            return false;
        }
        return true;
    }

    bool NetSession::Join(int foundIndex)
    {
        if (foundIndex < 0 || foundIndex >= static_cast<int>(found_.size()))
        {
            return false;
        }
        const auto index = static_cast<std::size_t>(foundIndex);
        if (index < serverGames_.size())
        {
            const std::string id = serverGames_[index];
            Leave();
            StopFinding();
            opening_ = Net::OnlineSession::Join(*client_, id);
            openingError_ = Game::TrMark("could not join: {0}");
            return true;
        }
        const Lan::FoundGame game = games_[index];
        Leave();
        StopFinding();
        try
        {
            Enter(Lan::Session::Join(name_, game));
        }
        catch (const std::exception& failure)
        {
            Fail(Game::TrFormat("could not join: {0}", {failure.what()}));
            return false;
        }
        return true;
    }

    void NetSession::FinishOpening()
    {
        if (opening_ == nullptr)
        {
            return;
        }
        opening_->Update();
        switch (opening_->GetStage())
        {
        case Net::OnlineSession::Stage::Opening: return;
        case Net::OnlineSession::Stage::Open: Enter(std::move(opening_)); return;
        case Net::OnlineSession::Stage::Failed: break;
        }
        Fail(Game::TrFormat(openingError_, {ServerErrorText(opening_->Failure())}));
        opening_.reset();
    }

    void NetSession::Enter(std::unique_ptr<Net::GameSession> session)
    {
        session_ = std::move(session);
        endTold_ = false;
        // A bad network for the tests (tools/net_two_players.sh NET_LOSS, NET_LATENCY).
        const double loss = std::clamp(TestNumber("GALAXY_NET_LOSS"), 0.0, 1.0);
        const double latency = std::clamp(TestNumber("GALAXY_NET_LATENCY"), 0.0, 2000.0);
        if (loss > 0.0 || latency > 0.0)
        {
            session_->SimulateBadNetwork(loss, latency);
            std::cout << "GalaxyEggbert: multiplayer: a simulated network: loss " << loss << ", latency "
                      << latency << " ms." << std::endl;
        }
    }

    void NetSession::Leave()
    {
        opening_.reset();
        if (session_ == nullptr)
        {
            return;
        }
        session_.reset();
        received_.clear();
        StopFinding(); // the list was of before; the next search makes it again
    }

    void NetSession::StartGame()
    {
        if (session_ != nullptr)
        {
            session_->SetState(Lan::State::Playing);
        }
    }

    void NetSession::EndGame()
    {
        if (session_ != nullptr)
        {
            session_->SetState(Lan::State::Lobby);
        }
    }

    void NetSession::Update()
    {
        FinishFind();
        FinishOpening();
        if (session_ == nullptr)
        {
            return;
        }
        session_->Update();
        for (const auto& [sender, bytes] : session_->TakeReceived())
        {
            if (auto message = Net::Decode(bytes.data(), bytes.size()))
            {
                received_.push_back({sender, std::move(*message)});
            }
            else
            {
                ++rejected_;
            }
        }
    }

    bool NetSession::Send(const Net::Message& message)
    {
        if (session_ == nullptr)
        {
            return false;
        }
        session_->Send(Net::Encode(message), Net::IsReliable(message.kind));
        return true;
    }

    std::vector<std::pair<std::uint8_t, std::string>> NetSession::TakeJoined()
    {
        std::vector<std::pair<std::uint8_t, std::string>> joined;
        if (session_ != nullptr)
        {
            for (auto& player : session_->TakeJoined())
            {
                joined.emplace_back(player.id, std::move(player.name));
            }
        }
        return joined;
    }

    std::vector<std::uint8_t> NetSession::TakeLeft()
    {
        return session_ != nullptr ? session_->TakeLeft() : std::vector<std::uint8_t>{};
    }

    bool NetSession::TakeEnded(std::string& reason)
    {
        if (session_ == nullptr || endTold_ || !session_->Ended())
        {
            return false;
        }
        endTold_ = true;
        reason = EndText(*session_->Ended());
        return true;
    }

    std::string NetSession::NameOf(std::uint8_t id) const
    {
        if (session_ != nullptr)
        {
            const auto& players = session_->Players();
            const auto player = std::ranges::find(players, id, &Lan::Player::id);
            if (player != players.end())
            {
                return player->name;
            }
        }
        return {};
    }
}
