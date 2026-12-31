#include <GalaxyEggbert/Net/LanSession.hpp>

#include <GalaxyEggbert/Net/Enet.hpp>

#include <algorithm>
#include <chrono>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace GalaxyEggbert::Net::Lan
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        constexpr std::size_t kMostConnections = 31;
        constexpr auto kJoinTime = std::chrono::seconds(5);
        constexpr std::uint32_t kLeaveMilliseconds = 150;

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

        class HostSession final : public Session
        {
        public:
            HostSession(std::string name, const Properties& properties, int mostPlayers, std::uint16_t port)
                : enet_(CreateEnetHost(port, kMostConnections)), name_(std::move(name)), properties_(properties),
                  mostPlayers_(mostPlayers)
            {
                std::random_device random;
                instance_ = (static_cast<std::uint64_t>(random()) << 32 | random()) | 1; // 0 would say "not told"
                isHost_ = true;
                AddPlayer({0, name_, true});
                beacon_.emplace([this] { return Describe(); });
            }

            ~HostSession() override
            {
                TransmitDelayed(true);
                Disconnect(enet_.get(), kLeaveMilliseconds);
            }

            void Update() override
            {
                if (ended_)
                {
                    return;
                }
                beacon_->Update();
                TransmitDelayed();
                ENetEvent event{};
                int result = 0;
                while ((result = enet_host_service(enet_.get(), &event, 0)) > 0)
                {
                    if (event.type == ENET_EVENT_TYPE_DISCONNECT)
                    {
                        Disconnected(event.peer);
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

            void SetState(State state) override
            {
                if (state_ != state)
                {
                    state_ = state;
                    SendToGuests(Encode(state));
                }
            }

            [[nodiscard]] std::uint16_t Port() const noexcept override { return enet_->address.port; }

        private:
            struct Guest
            {
                ENetPeer* peer = nullptr;
                std::uint8_t id = 0;
            };

            void Transmit(std::uint8_t receiver, const Bytes& packet, bool reliable) override
            {
                const auto guest = std::ranges::find(guests_, receiver, &Guest::id);
                if (guest != guests_.end())
                {
                    SendTo(guest->peer, packet, reliable);
                }
            }

            void SendToGuests(const Bytes& bytes) const
            {
                for (const Guest& guest : guests_)
                {
                    SendTo(guest.peer, bytes);
                }
            }

            void Gets(ENetPeer* peer, std::span<const std::uint8_t> bytes)
            {
                switch (static_cast<Tag>(bytes.front()))
                {
                case Tag::Hello:
                    if (const auto hello = DecodeHello(bytes))
                    {
                        GetsHello(peer, *hello);
                    }
                    break;
                case Tag::GameData:
                    if (auto data = DecodeGameData(bytes))
                    {
                        GetsGameData(peer, bytes, std::move(*data));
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

            void GetsHello(ENetPeer* peer, const Hello& hello)
            {
                const bool saidBefore = std::ranges::contains(guests_, peer, &Guest::peer);
                if (saidBefore || hello.names.size() != 1)
                {
                    enet_peer_disconnect(peer, saidBefore ? kGoodbye : kNotJoinable);
                    return;
                }
                if (static_cast<int>(Players().size()) >= mostPlayers_)
                {
                    enet_peer_disconnect(peer, kNotJoinable); // someone else took the last place
                    return;
                }
                Player player;
                player.name = hello.names.front();
                if (freeIds_.empty())
                {
                    player.id = nextId_++;
                }
                else
                {
                    player.id = freeIds_.back();
                    freeIds_.pop_back();
                }

                SendTo(peer, Encode(Welcome{{player.id}, Players(), properties_, state_}));
                SendTo(peer, Encode(Settings{static_cast<std::uint8_t>(mostPlayers_), 0, true, false}));
                SendToGuests(Encode(Joined{{player}})); // the newcomer is not among them yet
                guests_.push_back({peer, player.id});
                AddPlayer(std::move(player));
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

            void Disconnected(ENetPeer* peer)
            {
                const auto guest = std::ranges::find(guests_, peer, &Guest::peer);
                if (guest == guests_.end())
                {
                    return; // he never said hello
                }
                const std::uint8_t id = guest->id;
                guests_.erase(guest);
                freeIds_.push_back(id);
                RemovePlayer(id);
                SendToGuests(Encode(Left{{id}}));
            }

            [[nodiscard]] Announce Describe() const
            {
                Announce announce;
                announce.port = Port();
                announce.players = static_cast<std::int32_t>(Players().size());
                announce.mostPlayers = mostPlayers_;
                announce.freePlaces = std::max(mostPlayers_ - announce.players, 0);
                announce.host = name_;
                announce.properties = properties_;
                announce.instance = instance_;
                return announce;
            }

            HostPointer enet_;
            std::string name_;
            Properties properties_;
            int mostPlayers_ = 0;
            State state_ = State::Lobby;
            std::uint64_t instance_ = 0;
            std::optional<Beacon> beacon_;
            std::vector<Guest> guests_; // those who have said hello
            std::vector<std::uint8_t> freeIds_;
            std::uint8_t nextId_ = 1;
        };

        class GuestSession final : public Session
        {
        public:
            GuestSession(std::string name, const FoundGame& found) : enet_(CreateEnetHost(0, 1)), name_(std::move(name))
            {
                ENetAddress address{};
                if (enet_address_set_host_ip(&address, found.address.c_str()) == 0)
                {
                    address.port = found.announce.port;
                    host_ = enet_host_connect(enet_.get(), &address, kChannels, 0);
                }
                const auto end = Clock::now() + kJoinTime;
                while (host_ != nullptr && !welcomed_ && !ended_ && Clock::now() < end)
                {
                    Pump(1);
                }
                if (!welcomed_ || ended_)
                {
                    Disconnect(enet_.get(), kLeaveMilliseconds);
                    throw std::runtime_error(refused_ ? "The network session is not joinable."
                                                      : "The requested network session could not be found.");
                }
            }

            ~GuestSession() override
            {
                TransmitDelayed(true);
                Disconnect(enet_.get(), kLeaveMilliseconds);
            }

            void Update() override
            {
                if (!ended_)
                {
                    TransmitDelayed();
                    Pump(0);
                }
            }

            void SetState(State) override {} // the host's

            [[nodiscard]] std::uint16_t Port() const noexcept override { return enet_->address.port; }

        private:
            void Transmit(std::uint8_t, const Bytes& packet, bool reliable) override
            {
                if (host_ != nullptr)
                {
                    SendTo(host_, packet, reliable);
                }
            }

            // Sends what waits and takes what has come; waits @p milliseconds at most for the first.
            void Pump(std::uint32_t milliseconds)
            {
                ENetEvent event{};
                int result = 0;
                while (!ended_ && (result = enet_host_service(enet_.get(), &event, milliseconds)) > 0)
                {
                    milliseconds = 0;
                    if (event.type == ENET_EVENT_TYPE_CONNECT)
                    {
                        SendTo(host_, Encode(Hello{{name_}}));
                    }
                    else if (event.type == ENET_EVENT_TYPE_DISCONNECT)
                    {
                        host_ = nullptr;
                        refused_ = event.data == kNotJoinable;
                        ended_ = event.data == kRemoved ? End::RemovedByHost : End::HostLeft;
                    }
                    else if (event.type == ENET_EVENT_TYPE_RECEIVE)
                    {
                        const PacketPointer packet(event.packet);
                        if (packet->dataLength > 0)
                        {
                            Gets({packet->data, packet->dataLength});
                        }
                    }
                }
                if (result < 0)
                {
                    ended_ = End::NetworkFailed;
                }
            }

            void Gets(std::span<const std::uint8_t> bytes)
            {
                switch (static_cast<Tag>(bytes.front()))
                {
                case Tag::Welcome:
                    if (const auto welcome = DecodeWelcome(bytes))
                    {
                        GetsWelcome(*welcome);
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
                        data && data->receiver == localId_ && data->sender != localId_ && Knows(data->sender))
                    {
                        AddReceived(data->sender, std::move(data->bytes));
                    }
                    break;
                default:
                    break; // the lobby and the match are told by the game's own messages
                }
            }

            void GetsWelcome(const Welcome& welcome)
            {
                const auto host = std::ranges::find(welcome.players, true, &Player::host);
                if (welcomed_ || welcome.yourIds.size() != 1 || host == welcome.players.end())
                {
                    return;
                }
                welcomed_ = true;
                localId_ = welcome.yourIds.front();
                hostId_ = host->id;
                for (const Player& player : welcome.players)
                {
                    AddPlayer(player);
                }
                AddPlayer({localId_, name_, false});
            }

            HostPointer enet_;
            std::string name_;
            ENetPeer* host_ = nullptr; // null once disconnected
            bool welcomed_ = false;
            bool refused_ = false;
        };
    }

    bool Available() noexcept { return true; }

    std::unique_ptr<Session> Session::Host(const std::string& name, const Properties& properties, int mostPlayers,
                                           std::uint16_t port)
    {
        return std::make_unique<HostSession>(name, properties, mostPlayers, port);
    }

    std::unique_ptr<Session> Session::Join(const std::string& name, const FoundGame& found)
    {
        return std::make_unique<GuestSession>(name, found);
    }
}
