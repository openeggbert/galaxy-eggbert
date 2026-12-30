#include <GalaxyEggbert/Net/LanSession.hpp>

#include <GalaxyEggbert/Net/Enet.hpp>
#include <GalaxyEggbert/Net/NetProtocol.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <iostream>
#include <map>
#include <numbers>
#include <random>
#include <utility>

namespace GalaxyEggbert::Net::Lan
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        constexpr std::size_t kMostConnections = 31;
        constexpr std::size_t kChannels = 2; // the second was for speech; the released versions open it
        constexpr std::uint8_t kChannel = 0;
        constexpr std::size_t kLargestPacket = 128 * 1024; // the game's own are a few kilobytes

        constexpr auto kJoinTime = std::chrono::seconds(5);
        constexpr auto kLeaveTime = std::chrono::milliseconds(150);

        // Why a connection is ended: a number that goes with it.
        constexpr std::uint32_t kGoodbye = 0;
        constexpr std::uint32_t kRemoved = 0x524D5648;     // "RMVH"
        constexpr std::uint32_t kNotJoinable = 0x4A4E4F54; // "JNOT"

        struct HostDeleter
        {
            void operator()(ENetHost* host) const { enet_host_destroy(host); }
        };
        using HostPointer = std::unique_ptr<ENetHost, HostDeleter>;

        struct PacketDeleter
        {
            void operator()(ENetPacket* packet) const { enet_packet_destroy(packet); }
        };
        using PacketPointer = std::unique_ptr<ENetPacket, PacketDeleter>;

        void SendTo(ENetPeer* peer, const Bytes& bytes, bool reliable = true)
        {
            const std::uint32_t flags = reliable ? ENET_PACKET_FLAG_RELIABLE : ENET_PACKET_FLAG_UNSEQUENCED;
            PacketPointer packet(enet_packet_create(bytes.data(), bytes.size(), flags));
            if (packet != nullptr && enet_peer_send(peer, kChannel, packet.get()) == 0)
            {
                (void)packet.release(); // ENet's from now on
            }
        }

        // Which packets of a bad network are lost, and when the others go out.
        class BadNetwork
        {
        public:
            struct Packet
            {
                std::uint8_t receiver = 0;
                Bytes bytes;
                bool reliable = true;
            };

            void Set(double loss, double latencyMilliseconds)
            {
                loss_ = std::clamp(loss, 0.0, 1.0);
                latency_ = std::max(latencyMilliseconds, 0.0);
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
            double loss_ = 0.0;
            double latency_ = 0.0;
            std::mt19937 random_{std::random_device{}()};
            std::multimap<Clock::time_point, Packet> loose_;
            std::deque<std::pair<Clock::time_point, Packet>> inOrder_;
        };
    }

    bool Available() noexcept { return true; }

    struct Session::Impl
    {
        // --- Both ---------------------------------------------------------------------------------
        HostPointer enet;
        bool isHost = false;
        std::uint8_t localId = 0;
        std::uint8_t hostId = 0;
        std::vector<Player> players;
        std::optional<End> ended;

        std::vector<Player> joined;
        std::vector<std::uint8_t> left;
        std::vector<Received> received;

        BadNetwork badNetwork;

        // --- The host -----------------------------------------------------------------------------
        struct Guest
        {
            ENetPeer* peer = nullptr;
            std::uint8_t id = 0;
        };
        std::vector<Guest> guests; // those who have said hello
        std::vector<std::uint8_t> freeIds;
        std::uint8_t nextId = 1;
        Properties properties;
        int mostPlayers = 0;
        State state = State::Lobby;
        std::uint64_t instance = 0;
        std::unique_ptr<Beacon> beacon;

        // --- The others ---------------------------------------------------------------------------
        std::string name;
        ENetPeer* hostPeer = nullptr; // null once disconnected
        bool welcomed = false;
        bool refused = false;

        // The connection @p player's packets take from here; null when there is none.
        [[nodiscard]] ENetPeer* PeerOf(std::uint8_t player) const
        {
            if (!isHost)
            {
                return hostPeer;
            }
            const auto guest = std::ranges::find(guests, player, &Guest::id);
            return guest != guests.end() ? guest->peer : nullptr;
        }

        [[nodiscard]] bool Knows(std::uint8_t player) const
        {
            return std::ranges::find(players, player, &Player::id) != players.end();
        }

        void SendToGuests(const Bytes& bytes) const
        {
            for (const Guest& guest : guests)
            {
                SendTo(guest.peer, bytes);
            }
        }

        void AddPlayer(Player player)
        {
            player.name = CleanText(player.name, kMaxName);
            players.push_back(player);
            joined.push_back(std::move(player));
        }

        void RemovePlayer(std::uint8_t id)
        {
            if (std::erase_if(players, [id](const Player& player) { return player.id == id; }) > 0)
            {
                left.push_back(id);
            }
        }

        void SendHeld(Clock::time_point until)
        {
            for (const auto& packet : badNetwork.Due(until))
            {
                if (ENetPeer* peer = PeerOf(packet.receiver))
                {
                    SendTo(peer, packet.bytes, packet.reliable);
                }
            }
        }

        // --- What comes ---------------------------------------------------------------------------
        void HostGetsHello(ENetPeer* peer, const Hello& hello)
        {
            const bool saidBefore = std::ranges::find(guests, peer, &Guest::peer) != guests.end();
            if (saidBefore || hello.names.size() != 1)
            {
                enet_peer_disconnect(peer, saidBefore ? kGoodbye : kNotJoinable);
                return;
            }
            Player player;
            player.name = hello.names.front();
            if (freeIds.empty())
            {
                player.id = nextId++;
            }
            else
            {
                player.id = freeIds.back();
                freeIds.pop_back();
            }

            SendTo(peer, Encode(Welcome{{player.id}, players, properties, state}));
            SendTo(peer, Encode(Settings{static_cast<std::uint8_t>(mostPlayers), 0, true, false}));
            SendToGuests(Encode(Joined{{player}})); // the newcomer is not among them yet
            guests.push_back({peer, player.id});
            AddPlayer(std::move(player));
        }

        void HostGetsGameData(ENetPeer* peer, std::span<const std::uint8_t> bytes, GameData data)
        {
            const auto guest = std::ranges::find(guests, peer, &Guest::peer);
            if (guest == guests.end() || guest->id != data.sender)
            {
                return;
            }
            if (data.receiver == localId)
            {
                received.push_back({data.sender, std::move(data.bytes)});
            }
            else if (ENetPeer* receiver = PeerOf(data.receiver); receiver != nullptr && receiver != peer)
            {
                SendTo(receiver, {bytes.begin(), bytes.end()}, data.reliable);
            }
        }

        void HostGets(ENetPeer* peer, std::span<const std::uint8_t> bytes)
        {
            switch (static_cast<Tag>(bytes.front()))
            {
            case Tag::Hello:
                if (const auto hello = DecodeHello(bytes))
                {
                    HostGetsHello(peer, *hello);
                }
                break;
            case Tag::GameData:
                if (auto data = DecodeGameData(bytes))
                {
                    HostGetsGameData(peer, bytes, std::move(*data));
                }
                break;
            case Tag::Welcome:
            case Tag::Joined:
            case Tag::Left:
            case Tag::State:
            case Tag::Settings:
                enet_peer_disconnect(peer, kGoodbye); // only a host says these
                break;
            default:
                break;
            }
        }

        void GuestGetsWelcome(const Welcome& welcome)
        {
            const auto host = std::ranges::find(welcome.players, true, &Player::host);
            if (welcomed || welcome.yourIds.size() != 1 || host == welcome.players.end())
            {
                return;
            }
            welcomed = true;
            localId = welcome.yourIds.front();
            hostId = host->id;
            for (const Player& player : welcome.players)
            {
                AddPlayer(player);
            }
            AddPlayer({localId, name, false});
        }

        void GuestGets(std::span<const std::uint8_t> bytes)
        {
            switch (static_cast<Tag>(bytes.front()))
            {
            case Tag::Welcome:
                if (const auto welcome = DecodeWelcome(bytes))
                {
                    GuestGetsWelcome(*welcome);
                }
                break;
            case Tag::Joined:
                if (const auto news = DecodeJoined(bytes))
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
                    data && data->receiver == localId && data->sender != localId && Knows(data->sender))
                {
                    received.push_back({data->sender, std::move(data->bytes)});
                }
                break;
            default:
                break; // the lobby and the match are told by the game's own messages
            }
        }

        void Disconnected(ENetPeer* peer, std::uint32_t why)
        {
            if (!isHost)
            {
                hostPeer = nullptr;
                refused = why == kNotJoinable;
                ended = why == kRemoved ? End::RemovedByHost : End::HostLeft;
                return;
            }
            const auto guest = std::ranges::find(guests, peer, &Guest::peer);
            if (guest == guests.end())
            {
                return; // he never said hello
            }
            const std::uint8_t id = guest->id;
            guests.erase(guest);
            freeIds.push_back(id);
            RemovePlayer(id);
            SendToGuests(Encode(Left{{id}}));
        }

        // Sends what waits and takes what has come; waits @p milliseconds at most for the first.
        void Pump(std::uint32_t milliseconds)
        {
            ENetEvent event{};
            int result = 0;
            while (!ended && (result = enet_host_service(enet.get(), &event, milliseconds)) > 0)
            {
                milliseconds = 0;
                switch (event.type)
                {
                case ENET_EVENT_TYPE_CONNECT:
                    if (!isHost)
                    {
                        SendTo(hostPeer, Encode(Hello{{name}}));
                    }
                    break;
                case ENET_EVENT_TYPE_DISCONNECT:
                    Disconnected(event.peer, event.data);
                    break;
                case ENET_EVENT_TYPE_RECEIVE:
                {
                    const PacketPointer packet(event.packet);
                    const std::span<const std::uint8_t> bytes(packet->data, packet->dataLength);
                    if (!bytes.empty())
                    {
                        isHost ? HostGets(event.peer, bytes) : GuestGets(bytes);
                    }
                    break;
                }
                case ENET_EVENT_TYPE_NONE:
                    break;
                }
            }
            if (result < 0)
            {
                ended = End::NetworkFailed;
            }
        }

        [[nodiscard]] Announce Describe() const
        {
            Announce announce;
            announce.port = enet->address.port;
            announce.players = static_cast<std::int32_t>(players.size());
            announce.mostPlayers = mostPlayers;
            announce.freePlaces = std::max(mostPlayers - announce.players, 0);
            announce.host = name;
            announce.properties = properties;
            announce.instance = instance;
            return announce;
        }
    };

    namespace
    {
        // On @p port for others to connect to; on a free one when it is 0.
        HostPointer CreateEnetHost(std::uint16_t port, std::size_t connections)
        {
            StartEnet();
            const ENetAddress address{ENET_HOST_ANY, port};
            HostPointer host(enet_host_create(&address, connections, kChannels, 0, 0));
            if (host == nullptr)
            {
                throw std::runtime_error("Failed to use UDP port " + std::to_string(port) + ".");
            }
            host->maximumPacketSize = kLargestPacket;
            return host;
        }
    }

    Session::Session(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

    std::unique_ptr<Session> Session::Host(const std::string& name, const Properties& properties, int mostPlayers,
                                           std::uint16_t port)
    {
        std::unique_ptr<Session> session(new Session(std::make_unique<Impl>()));
        Impl& game = *session->impl_;
        game.enet = CreateEnetHost(port, kMostConnections);
        game.isHost = true;
        game.name = name;
        game.properties = properties;
        game.mostPlayers = mostPlayers;
        std::random_device random;
        game.instance = (static_cast<std::uint64_t>(random()) << 32 | random()) | 1; // 0 would say "not told"
        game.AddPlayer({0, name, true});
        game.beacon = std::make_unique<Beacon>([&game] { return game.Describe(); });
        return session;
    }

    std::unique_ptr<Session> Session::Join(const std::string& name, const FoundGame& found)
    {
        std::unique_ptr<Session> session(new Session(std::make_unique<Impl>()));
        Impl& game = *session->impl_;
        game.enet = CreateEnetHost(0, 1);
        game.name = name;
        ENetAddress address{};
        if (enet_address_set_host_ip(&address, found.address.c_str()) == 0)
        {
            address.port = found.announce.port;
            game.hostPeer = enet_host_connect(game.enet.get(), &address, kChannels, 0);
        }
        const auto end = Clock::now() + kJoinTime;
        while (game.hostPeer != nullptr && !game.welcomed && !game.ended && Clock::now() < end)
        {
            game.Pump(1);
        }
        if (!game.welcomed || game.ended)
        {
            throw std::runtime_error(game.refused ? "The network session is not joinable."
                                                  : "The requested network session could not be found.");
        }
        return session;
    }

    Session::~Session()
    {
        ENetHost* enet = impl_->enet.get();
        if (enet == nullptr)
        {
            return; // it never came to be
        }
        impl_->SendHeld(Clock::time_point::max());
        const std::span<ENetPeer> peers(enet->peers, enet->peerCount);
        const auto connected = [](const ENetPeer& peer) { return peer.state != ENET_PEER_STATE_DISCONNECTED; };
        for (ENetPeer& peer : peers)
        {
            enet_peer_disconnect_later(&peer, kGoodbye); // once everything sent has arrived
        }
        const auto end = Clock::now() + kLeaveTime;
        ENetEvent event{};
        while (std::ranges::any_of(peers, connected) && Clock::now() < end && enet_host_service(enet, &event, 5) >= 0)
        {
            if (event.type == ENET_EVENT_TYPE_RECEIVE)
            {
                enet_packet_destroy(event.packet);
            }
        }
        for (ENetPeer& peer : peers)
        {
            enet_peer_disconnect_now(&peer, kGoodbye); // whoever did not answer in time
        }
    }

    void Session::Update()
    {
        if (impl_->ended)
        {
            return;
        }
        if (impl_->beacon != nullptr)
        {
            impl_->beacon->Update();
        }
        impl_->SendHeld(Clock::now());
        impl_->Pump(0);
    }

    void Session::Send(const Bytes& bytes, bool reliable)
    {
        for (const Player& player : impl_->players)
        {
            if (player.id == impl_->localId || impl_->badNetwork.Loses(reliable))
            {
                continue;
            }
            Bytes packet = Encode(GameData{impl_->localId, player.id, reliable, bytes});
            if (impl_->badNetwork.Delays())
            {
                impl_->badNetwork.Hold({player.id, std::move(packet), reliable});
            }
            else if (ENetPeer* peer = impl_->PeerOf(player.id))
            {
                SendTo(peer, packet, reliable);
            }
        }
    }

    void Session::SetState(State state)
    {
        if (impl_->isHost && impl_->state != state)
        {
            impl_->state = state;
            impl_->SendToGuests(Encode(state));
        }
    }

    void Session::SimulateBadNetwork(double loss, double latencyMilliseconds)
    {
        impl_->badNetwork.Set(loss, latencyMilliseconds);
    }

    std::uint16_t Session::Port() const noexcept { return impl_->enet->address.port; }
    bool Session::IsHost() const noexcept { return impl_->isHost; }
    std::uint8_t Session::LocalId() const noexcept { return impl_->localId; }
    std::uint8_t Session::HostId() const noexcept { return impl_->hostId; }
    const std::vector<Player>& Session::Players() const noexcept { return impl_->players; }
    std::optional<Session::End> Session::Ended() const noexcept { return impl_->ended; }

    std::vector<Player> Session::TakeJoined() { return std::exchange(impl_->joined, {}); }
    std::vector<std::uint8_t> Session::TakeLeft() { return std::exchange(impl_->left, {}); }
    std::vector<Session::Received> Session::TakeReceived() { return std::exchange(impl_->received, {}); }
}
