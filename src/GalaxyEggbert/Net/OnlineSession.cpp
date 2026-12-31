#include <GalaxyEggbert/Net/OnlineSession.hpp>

#include <GalaxyEggbert/Net/Enet.hpp>
#include <GalaxyEggbert/Net/RelayLink.hpp>

#include <algorithm>
#include <chrono>
#include <future>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace GalaxyEggbert::Net
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using namespace Lan;
        using Server::Error;
        using Server::Game;
        using Server::RelayLink;
        using Server::RelayTicket;

        constexpr auto kOpeningTime = std::chrono::seconds(20);
        constexpr auto kHelloEvery = std::chrono::milliseconds(500);
        constexpr auto kLookEvery = std::chrono::seconds(1);      // who is in the game
        constexpr auto kLookSoon = std::chrono::milliseconds(100); // when there is a reason to
        constexpr auto kRenewEvery = std::chrono::seconds(30);    // our place: the server keeps it for 90
        constexpr auto kTryAgainAfter = std::chrono::seconds(1);
        // The server or the relay out of reach for less than this does no harm: the players only stand
        // still. ENet waits somewhat longer, so that it is not the first to give up.
        constexpr auto kOutage = std::chrono::seconds(15);
        constexpr std::uint32_t kPeerTimeoutLeast = 20000;
        constexpr std::uint32_t kPeerTimeoutMost = 30000;

        constexpr std::size_t kMostConnections = 31;
        constexpr std::uint32_t kLeaveMilliseconds = 250; // there and back through the relay
        constexpr std::uint8_t kReliableChannel = 0;
        constexpr std::uint8_t kLooseChannel = 1;

        template <class Answer>
        bool IsReady(const std::future<Answer>& answer)
        {
            return answer.valid() && answer.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
        }

        // Something that may be away for a while, but not for too long.
        class Outage
        {
        public:
            void Begin()
            {
                if (!since_)
                {
                    since_ = Clock::now();
                }
            }
            void End() { since_.reset(); }
            [[nodiscard]] bool TooLong() const { return since_ && Clock::now() - *since_ > kOutage; }

        private:
            std::optional<Clock::time_point> since_;
        };

        // What the host and the others have in common: entering, the server's list of who is there, the
        // relay, ENet, and leaving.
        class Session : public OnlineSession
        {
        public:
            Session(Server::Client& client, std::future<Server::Client::Entered> entering)
                : client_(client), entering_(std::move(entering))
            {
            }

            [[nodiscard]] Stage GetStage() const noexcept override { return stage_; }
            [[nodiscard]] const std::string& Failure() const noexcept override { return failure_; }

            void Update() override
            {
                if (ended_ || stage_ == Stage::Failed)
                {
                    return;
                }
                if (entering_.valid())
                {
                    FinishEntering();
                }
                if (relay_ != nullptr)
                {
                    KeepRelay();
                    KeepLooking();
                    TransmitDelayed();
                    Pump();
                }
                if (stage_ == Stage::Opening && (ended_ || Clock::now() > openUntil_))
                {
                    Fail(Server::kNoConnection);
                }
            }

        protected:
            // From the first class that is destroyed: what is done here needs Transmit().
            void LeaveGame()
            {
                if (entering_.valid())
                {
                    client_.Leave(std::move(entering_));
                }
                if (enet_ != nullptr && !ended_)
                {
                    TransmitDelayed(true);
                    Disconnect(enet_.get(), kLeaveMilliseconds);
                }
                relay_.reset();
                if (!game_.id.empty())
                {
                    client_.Leave(game_.id);
                }
            }

            // The relay has let us in.
            virtual void Entered() = 0;
            virtual void Connected(ENetPeer* peer) = 0;
            virtual void Disconnected(ENetPeer* peer, std::uint32_t why) = 0;
            virtual void Gets(ENetPeer* peer, std::span<const std::uint8_t> bytes) = 0;
            // These machines are not in the server's list any more, which is @p now.
            virtual void Gone(const std::vector<std::string>& machines, const Game& now) = 0;
            // Something to ask the server for now, instead of who is there.
            virtual std::future<Game> Change() { return {}; }
            virtual void Tick() {}

            void Open() { stage_ = Stage::Open; }

            void Fail(std::string_view code)
            {
                stage_ = Stage::Failed;
                failure_ = code;
            }

            void SendOver(ENetPeer* peer, const Bytes& packet, bool reliable = true)
            {
                SendTo(peer, packet, reliable, reliable ? kReliableChannel : kLooseChannel);
            }

            void LookSoon() { nextLook_ = std::min(nextLook_, lastLook_ + kLookSoon); }

            [[nodiscard]] std::string MachineOf(const ENetPeer* peer) const { return relay_->MachineAt(peer->address.port); }

            Server::Client& client_;
            Game game_; // as the server last told it
            std::unique_ptr<RelayLink> relay_;
            HostPointer enet_;

        private:
            // --- Entering ---------------------------------------------------------------------------
            std::optional<RelayTicket> TakeEntered()
            {
                try
                {
                    auto [game, ticket] = entering_.get();
                    game_ = std::move(game);
                    return std::move(ticket);
                }
                catch (const Error& error)
                {
                    Fail(error.Code());
                    return std::nullopt;
                }
            }

            void FinishEntering()
            {
                if (!IsReady(entering_))
                {
                    return;
                }
                auto ticket = TakeEntered();
                if (!ticket)
                {
                    return;
                }
                try
                {
                    StartEnet();
                    ENetAddress address{};
                    enet_address_set_host_ip(&address, "127.0.0.1"); // only RelayLink talks to it
                    enet_.reset(enet_host_create(&address, kMostConnections, kChannels, 0, 0));
                    if (enet_ == nullptr)
                    {
                        throw std::runtime_error("no socket");
                    }
                    enet_->maximumPacketSize = kLargestPacket;
                    relay_ = std::make_unique<RelayLink>(client_.Server(), std::move(*ticket), enet_->address.port);
                    relay_->SetMachines(OtherMachines());
                }
                catch (const std::exception&)
                {
                    Fail(Server::kNoConnection);
                    return;
                }
                lastLook_ = Clock::now();
                nextLook_ = lastLook_ + kLookEvery;
                nextRenewal_ = lastLook_ + kRenewEvery;
            }

            // --- The relay --------------------------------------------------------------------------
            void KeepRelay()
            {
                switch (relay_->GetState())
                {
                case RelayLink::State::Ready:
                    relayOutage_.End();
                    if (!entered_)
                    {
                        entered_ = true;
                        Entered();
                    }
                    if (relay_->TakeStranger())
                    {
                        LookSoon();
                    }
                    return;
                case RelayLink::State::Connecting:
                    return;
                case RelayLink::State::Failed:
                    break;
                }
                relayOutage_.Begin();
                if (relayOutage_.TooLong())
                {
                    ended_ = End::NetworkFailed;
                }
                else if (IsReady(ticket_))
                {
                    try
                    {
                        relay_->Reconnect(ticket_.get());
                    }
                    catch (const Error&)
                    {
                        // Why, the next look at the game tells.
                    }
                }
                else if (!ticket_.valid() && Clock::now() > nextTicket_)
                {
                    nextTicket_ = Clock::now() + kTryAgainAfter;
                    ticket_ = client_.Ticket(game_.id);
                }
            }

            // --- Who is in the game -----------------------------------------------------------------
            [[nodiscard]] std::vector<std::string> OtherMachines() const
            {
                std::vector<std::string> machines;
                for (const Server::Member& member : game_.members)
                {
                    if (member.machine != game_.machine)
                    {
                        machines.push_back(member.machine);
                    }
                }
                return machines;
            }

            void KeepLooking()
            {
                if (IsReady(look_))
                {
                    try
                    {
                        Seen(look_.get());
                        lookOutage_.End();
                    }
                    catch (const Error& error)
                    {
                        LookFailed(error);
                    }
                    return;
                }
                const auto now = Clock::now();
                if (look_.valid() || now < lastLook_ + kLookSoon)
                {
                    return;
                }
                renewing_ = false;
                look_ = upToDate_ ? Change() : std::future<Game>();
                if (!look_.valid() && now >= nextLook_)
                {
                    renewing_ = now >= nextRenewal_;
                    look_ = client_.Look(game_.id, renewing_);
                    nextRenewal_ = renewing_ ? now + kRenewEvery : nextRenewal_;
                }
                if (look_.valid())
                {
                    lastLook_ = now;
                    nextLook_ = now + kLookEvery;
                }
            }

            void LookFailed(const Error& error)
            {
                upToDate_ = false;
                if (error.Passing())
                {
                    lookOutage_.Begin();
                    nextLook_ = lastLook_ + kTryAgainAfter;
                    nextRenewal_ = renewing_ ? nextLook_ : nextRenewal_;
                    if (lookOutage_.TooLong())
                    {
                        ended_ = End::NetworkFailed;
                    }
                }
                else if (error.Code() == "CONFLICT")
                {
                    LookSoon(); // the game changed meanwhile
                }
                else if (error.Code() == "NOT_FOUND")
                {
                    ended_ = End::HostLeft;
                }
                else if (error.Code() == "REMOVED_BY_HOST")
                {
                    ended_ = End::RemovedByHost;
                }
                else if (error.Code() == "UNAUTHENTICATED" || error.Code() == "NOT_AUTHORIZED")
                {
                    ended_ = End::SignedOut;
                }
                else
                {
                    ended_ = End::NetworkFailed;
                }
                if (ended_ && stage_ == Stage::Opening)
                {
                    Fail(error.Code());
                }
            }

            void Seen(Game game)
            {
                if (game.id != game_.id || game.machine != game_.machine || game.revision < game_.revision)
                {
                    return; // an older answer than what we know
                }
                std::vector<std::string> gone;
                for (const std::string& machine : OtherMachines())
                {
                    if (game.MemberAt(machine) == nullptr)
                    {
                        gone.push_back(machine);
                    }
                }
                Gone(gone, game); // game_ still says who they were
                game_ = std::move(game);
                upToDate_ = true;
                relay_->SetMachines(OtherMachines());
            }

            // --- ENet -------------------------------------------------------------------------------
            void Pump()
            {
                Tick();
                ENetEvent event{};
                int result = 0;
                while (!ended_ && (result = enet_host_service(enet_.get(), &event, 0)) > 0)
                {
                    if (event.type == ENET_EVENT_TYPE_CONNECT)
                    {
                        enet_peer_timeout(event.peer, 0, kPeerTimeoutLeast, kPeerTimeoutMost);
                        Connected(event.peer);
                    }
                    else if (event.type == ENET_EVENT_TYPE_DISCONNECT)
                    {
                        Disconnected(event.peer, event.data);
                    }
                    else if (event.type == ENET_EVENT_TYPE_RECEIVE)
                    {
                        const PacketPointer packet(event.packet);
                        if (packet->dataLength > 0)
                        {
                            Gets(event.peer, {packet->data, packet->dataLength});
                        }
                    }
                }
                if (result < 0)
                {
                    ended_ = End::NetworkFailed;
                }
            }

            Stage stage_ = Stage::Opening;
            std::string failure_;
            const Clock::time_point openUntil_ = Clock::now() + kOpeningTime;
            std::future<Server::Client::Entered> entering_;
            bool entered_ = false;

            std::future<RelayTicket> ticket_; // another one, the relay being lost
            Clock::time_point nextTicket_{};
            Outage relayOutage_;

            std::future<Game> look_; // the server's answer who is there, when it comes
            bool upToDate_ = true;   // the last answer was one: a change is made to what it said
            Clock::time_point lastLook_{};
            Clock::time_point nextLook_{};
            Clock::time_point nextRenewal_{};
            bool renewing_ = false;  // with the last look
            Outage lookOutage_;
        };

        // The server's number of a player goes into the packets with his name as the server has it: the
        // released versions compare both with the server's list.
        Player PlayerOf(const Server::Member& member, const Game& game)
        {
            return {member.player, member.name, member.machine == game.hostMachine};
        }

        class HostSession final : public Session
        {
        public:
            HostSession(Server::Client& client, const Properties& properties, int mostPlayers)
                : Session(client, client.Create(properties, mostPlayers))
            {
                isHost_ = true;
            }
            ~HostSession() override { LeaveGame(); }

            void SetState(State state) override { state_ = state; }

        private:
            struct Guest
            {
                ENetPeer* peer = nullptr;
                std::string machine;
                std::uint8_t id = 0;
            };

            void Transmit(std::uint8_t receiver, const Bytes& packet, bool reliable) override
            {
                const auto guest = std::ranges::find(guests_, receiver, &Guest::id);
                if (guest != guests_.end())
                {
                    SendOver(guest->peer, packet, reliable);
                }
            }

            void SendToGuests(const Bytes& packet, const ENetPeer* except = nullptr)
            {
                for (const Guest& guest : guests_)
                {
                    if (guest.peer != except)
                    {
                        SendOver(guest.peer, packet);
                    }
                }
            }

            void Entered() override
            {
                const Player us = PlayerOf(*game_.MemberAt(game_.machine), game_);
                localId_ = us.id;
                hostId_ = us.id;
                AddPlayer(us);
                Open();
            }

            std::future<Game> Change() override
            {
                return state_ != game_.state ? client_.SetState(game_, state_) : std::future<Game>();
            }

            void Tick() override
            {
                if (toldState_ != game_.state)
                {
                    toldState_ = game_.state;
                    SendToGuests(Encode(toldState_)); // the released versions then ask the server
                }
            }

            void Connected(ENetPeer* peer) override
            {
                if (MachineOf(peer).empty())
                {
                    enet_peer_disconnect(peer, kGoodbye); // some program of this computer
                }
            }

            void Disconnected(ENetPeer* peer, std::uint32_t) override
            {
                const auto guest = std::ranges::find(guests_, peer, &Guest::peer);
                if (guest != guests_.end())
                {
                    const std::uint8_t id = guest->id;
                    guests_.erase(guest);
                    RemovePlayer(id);
                    SendToGuests(Encode(Left{{id}}));
                }
            }

            void Gone(const std::vector<std::string>& machines, const Game&) override
            {
                for (const std::string& machine : machines)
                {
                    const auto guest = std::ranges::find(guests_, machine, &Guest::machine);
                    if (guest != guests_.end())
                    {
                        ENetPeer* peer = guest->peer;
                        Disconnected(peer, kGoodbye);
                        enet_peer_disconnect_now(peer, kGoodbye);
                    }
                }
            }

            void Gets(ENetPeer* peer, std::span<const std::uint8_t> bytes) override
            {
                if (static_cast<Tag>(bytes.front()) == Tag::Hello)
                {
                    if (const auto hello = DecodeHello(bytes))
                    {
                        GetsHello(peer, *hello);
                    }
                }
                else if (static_cast<Tag>(bytes.front()) == Tag::GameData)
                {
                    if (auto data = DecodeGameData(bytes))
                    {
                        GetsGameData(peer, bytes, std::move(*data));
                    }
                }
            }

            // The released versions say it again after every change of the server's list, and until they are
            // answered: every Hello gets its Welcome.
            void GetsHello(ENetPeer* peer, const Hello& hello)
            {
                const std::string machine = MachineOf(peer);
                const Server::Member* member = game_.MemberAt(machine);
                if (member == nullptr || hello.names != std::vector{member->name})
                {
                    return; // the server knows of no such player here
                }
                Welcome welcome;
                welcome.yourIds = {member->player};
                welcome.properties = game_.properties;
                for (const Server::Member& other : game_.members)
                {
                    if (other.machine == game_.machine ||
                        (other.machine != machine && std::ranges::contains(guests_, other.machine, &Guest::machine)))
                    {
                        welcome.players.push_back(PlayerOf(other, game_));
                    }
                }
                SendOver(peer, Encode(welcome));
                if (std::ranges::contains(guests_, peer, &Guest::peer))
                {
                    return;
                }
                Gone({machine}, game_); // an older connection of his, not yet given up
                const Player player = PlayerOf(*member, game_);
                SendToGuests(Encode(Joined{{player}}));
                guests_.push_back({peer, machine, player.id});
                AddPlayer(player);
            }

            void GetsGameData(ENetPeer* peer, std::span<const std::uint8_t> bytes, GameData data)
            {
                const auto guest = std::ranges::find(guests_, peer, &Guest::peer);
                if (guest == guests_.end() || guest->id != data.sender)
                {
                    return;
                }
                if (data.receiver == localId_)
                {
                    AddReceived(data.sender, std::move(data.bytes));
                }
                else if (data.receiver != data.sender)
                {
                    Transmit(data.receiver, {bytes.begin(), bytes.end()}, data.reliable);
                }
            }

            std::vector<Guest> guests_; // those who have said hello
            State state_ = State::Lobby;
            State toldState_ = State::Lobby;
        };

        class GuestSession final : public Session
        {
        public:
            GuestSession(Server::Client& client, const std::string& id) : Session(client, client.Join(id)) {}
            ~GuestSession() override { LeaveGame(); }

            void SetState(State) override {} // the host's

        private:
            void Transmit(std::uint8_t, const Bytes& packet, bool reliable) override
            {
                if (host_ != nullptr)
                {
                    SendOver(host_, packet, reliable);
                }
            }

            void Entered() override
            {
                localId_ = game_.MemberAt(game_.machine)->player;
                ENetAddress address = enet_->address;
                address.port = relay_->PortOf(game_.hostMachine);
                host_ = enet_host_connect(enet_.get(), &address, kChannels, 0);
                if (host_ == nullptr)
                {
                    Fail(Server::kNoConnection);
                }
            }

            void Connected(ENetPeer* peer) override
            {
                connected_ = connected_ || peer == host_;
                if (peer != host_)
                {
                    enet_peer_disconnect(peer, kGoodbye);
                }
            }

            void Tick() override
            {
                if (connected_ && !welcomed_ && Clock::now() >= nextHello_)
                {
                    nextHello_ = Clock::now() + kHelloEvery;
                    SendOver(host_, Encode(Hello{{game_.MemberAt(game_.machine)->name}}));
                }
            }

            void Disconnected(ENetPeer* peer, std::uint32_t why) override
            {
                if (peer == host_)
                {
                    host_ = nullptr;
                    connected_ = false;
                    HostGone(why == kRemoved ? End::RemovedByHost : End::HostLeft);
                }
            }

            void Gone(const std::vector<std::string>& machines, const Game& now) override
            {
                if (std::ranges::contains(machines, game_.hostMachine))
                {
                    HostGone(End::HostLeft);
                }
                for (const std::string& machine : machines)
                {
                    // The server gives a free number to the next one who comes. Then the host says when the one
                    // before has left, and may have done so already: the player with it now is the new one.
                    const std::uint8_t number = game_.MemberAt(machine)->player;
                    if (!std::ranges::contains(now.members, number, &Server::Member::player))
                    {
                        RemovePlayer(number);
                    }
                }
            }

            void HostGone(End why)
            {
                ended_ = why;
                if (!welcomed_)
                {
                    Fail("NOT_FOUND");
                }
            }

            void Gets(ENetPeer* peer, std::span<const std::uint8_t> bytes) override
            {
                if (peer != host_)
                {
                    return;
                }
                switch (static_cast<Tag>(bytes.front()))
                {
                case Tag::Welcome:
                    if (const auto welcome = DecodeWelcome(bytes))
                    {
                        GetsWelcome(*welcome);
                    }
                    break;
                case Tag::Joined:
                    if (const auto news = DecodeJoined(bytes); news && welcomed_)
                    {
                        for (const Player& player : news->players)
                        {
                            if (!Knows(player.id))
                            {
                                AddPlayer(player);
                            }
                        }
                    }
                    break;
                case Tag::Left:
                    if (const auto news = DecodeLeft(bytes))
                    {
                        std::ranges::for_each(news->ids, [this](std::uint8_t id) { RemovePlayer(id); });
                    }
                    break;
                case Tag::GameData:
                    if (auto data = DecodeGameData(bytes);
                        data && data->receiver == localId_ && data->sender != localId_ && Knows(data->sender))
                    {
                        AddReceived(data->sender, std::move(data->bytes));
                    }
                    break;
                default:
                    break;
                }
            }

            void GetsWelcome(const Welcome& welcome)
            {
                const auto host = std::ranges::find(welcome.players, true, &Player::host);
                if (welcomed_ || welcome.yourIds != std::vector{localId_} || host == welcome.players.end())
                {
                    return;
                }
                welcomed_ = true;
                hostId_ = host->id;
                for (const Player& player : welcome.players)
                {
                    AddPlayer(player);
                }
                AddPlayer(PlayerOf(*game_.MemberAt(game_.machine), game_));
                Open();
            }

            ENetPeer* host_ = nullptr; // null once disconnected
            bool connected_ = false;
            bool welcomed_ = false;
            Clock::time_point nextHello_{};
        };
    }

    std::unique_ptr<OnlineSession> OnlineSession::Host(Server::Client& client, const Properties& properties, int mostPlayers)
    {
        return std::make_unique<HostSession>(client, properties, mostPlayers);
    }

    std::unique_ptr<OnlineSession> OnlineSession::Join(Server::Client& client, const std::string& id)
    {
        return std::make_unique<GuestSession>(client, id);
    }
}
