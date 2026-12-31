#include <GalaxyEggbert/App/NetSession.hpp>

#include <GalaxyEggbert/Game/Localization.hpp>

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <iostream>

namespace GalaxyEggbert::App
{
    namespace
    {
        namespace Lan = Net::Lan;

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

    bool NetSession::SignIn(const std::string& name)
    {
        if (!Available())
        {
            error_ = Game::Tr("this build has no network game");
            return false;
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
        if (!endpoint.empty())
        {
            error_ = "this version has no internet play";
            return false;
        }
        return true;
    }

    // --- Looking for games ------------------------------------------------------------------------
    void NetSession::BeginFind(std::uint64_t contentHash)
    {
        if (search_ != nullptr)
        {
            return;
        }
        wanted_ = PropertiesOf(contentHash);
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
        if (search_ == nullptr || !search_->Update())
        {
            return;
        }
        games_.clear();
        found_.clear();
        for (const Lan::FoundGame& game : search_->Found())
        {
            const Lan::Announce& announce = game.announce;
            if (announce.freePlaces < 1 || announce.properties[Lan::kVersionSlot] != wanted_[Lan::kVersionSlot] ||
                announce.properties[Lan::kContentSlot] != wanted_[Lan::kContentSlot])
            {
                continue;
            }
            games_.push_back(game);
            found_.push_back({Net::CleanText(announce.host, Net::kMaxName), announce.players,
                              announce.properties[Lan::kWorldSlot].value_or(1)});
        }
        search_.reset();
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
        search_.reset();
        Lan::Properties properties = PropertiesOf(contentHash);
        properties[Lan::kWorldSlot] = world;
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
        if (foundIndex < 0 || foundIndex >= static_cast<int>(games_.size()))
        {
            return false;
        }
        const Lan::FoundGame game = games_[static_cast<std::size_t>(foundIndex)];
        Leave();
        search_.reset();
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
        if (session_ == nullptr)
        {
            return;
        }
        session_.reset();
        received_.clear();
        // The list was of before; the next search makes it again.
        games_.clear();
        found_.clear();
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
