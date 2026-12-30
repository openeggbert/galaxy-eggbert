#include <GalaxyEggbert/Net/LanSearch.hpp>

#include <GalaxyEggbert/Net/Enet.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <optional>
#include <utility>

namespace GalaxyEggbert::Net::Lan
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        constexpr auto kSearchTime = std::chrono::milliseconds(150);
        // Packets read at once: whoever floods the port must not stop the game.
        constexpr int kMostPacketsAtOnce = 256;

        // A UDP socket that never waits.
        class Socket
        {
        public:
            struct Packet
            {
                ENetAddress from;
                Bytes bytes;
            };

            // @p port 0: any free one.
            explicit Socket(std::uint16_t port)
            {
                StartEnet();
                socket_ = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
                if (socket_ == ENET_SOCKET_NULL)
                {
                    throw std::runtime_error("Failed to create a UDP socket.");
                }
                if (port != 0)
                {
                    // Two games on one machine may both host: both listen on the same port.
                    enet_socket_set_option(socket_, ENET_SOCKOPT_REUSEADDR, 1);
                }
                const ENetAddress address{ENET_HOST_ANY, port};
                if (enet_socket_set_option(socket_, ENET_SOCKOPT_BROADCAST, 1) != 0 ||
                    enet_socket_set_option(socket_, ENET_SOCKOPT_NONBLOCK, 1) != 0 ||
                    enet_socket_bind(socket_, &address) != 0)
                {
                    enet_socket_destroy(socket_);
                    throw std::runtime_error("Failed to use UDP port " + std::to_string(port) + ".");
                }
            }
            ~Socket() { enet_socket_destroy(socket_); }
            Socket(const Socket&) = delete;
            Socket& operator=(const Socket&) = delete;

            void Send(const ENetAddress& to, Bytes bytes) const
            {
                ENetBuffer buffer{};
                buffer.data = bytes.data();
                buffer.dataLength = bytes.size();
                enet_socket_send(socket_, &to, &buffer, 1);
            }

            // The next packet that has come; nullopt when there is none.
            [[nodiscard]] std::optional<Packet> Receive() const
            {
                Packet packet{};
                packet.bytes.resize(1500); // the most a packet of a local network holds
                ENetBuffer buffer{};
                buffer.data = packet.bytes.data();
                buffer.dataLength = packet.bytes.size();
                const int size = enet_socket_receive(socket_, &packet.from, &buffer, 1);
                if (size == 0)
                {
                    return std::nullopt;
                }
                // Less than nothing: one that could not be read. There may be others behind it.
                packet.bytes.resize(static_cast<std::size_t>(std::max(size, 0)));
                return packet;
            }

        private:
            ENetSocket socket_ = ENET_SOCKET_NULL;
        };

        bool SameGame(const FoundGame& known, const Announce& announce, const std::string& address)
        {
            if (known.announce.port != announce.port || known.announce.instance != announce.instance)
            {
                return false;
            }
            // Without an instance (the oldest hosts): the same address or the same name.
            return announce.instance != 0 || known.address == address || known.announce.host == announce.host;
        }
    }

    // --- Search -----------------------------------------------------------------------------------
    struct Search::Impl
    {
        Socket socket{0};
        Clock::time_point end = Clock::now() + kSearchTime;
    };

    Search::Search(const std::string& extraAddress) : impl_(std::make_unique<Impl>())
    {
        std::vector<ENetAddress> asked{{ENET_HOST_BROADCAST, kSearchPort}};
        // This machine too, for a second game on it: not every system hears its own broadcast.
        ENetAddress thisMachine{};
        enet_address_set_host_ip(&thisMachine, "127.0.0.1");
        thisMachine.port = kSearchPort;
        asked.push_back(thisMachine);
        if (const auto extra = ParseAddress(extraAddress, kSearchPort))
        {
            ENetAddress address{};
            if (enet_address_set_host(&address, extra->host.c_str()) == 0)
            {
                address.port = extra->port;
                asked.push_back(address);
            }
            else
            {
                std::cout << "GalaxyEggbert: multiplayer: \"" << extraAddress << "\" is not known; not asked." << std::endl;
            }
        }
        for (const ENetAddress& address : asked)
        {
            impl_->socket.Send(address, EncodeSearch());
        }
    }

    Search::~Search() = default;

    bool Search::Update()
    {
        for (int i = 0; i < kMostPacketsAtOnce; ++i)
        {
            const auto packet = impl_->socket.Receive();
            if (!packet)
            {
                break;
            }
            auto announce = DecodeAnnounce(packet->bytes);
            if (!announce)
            {
                continue;
            }
            const std::string address = AddressText(packet->from);
            const auto known = [&](const FoundGame& game) { return SameGame(game, *announce, address); };
            if (std::ranges::none_of(found_, known))
            {
                found_.push_back({std::move(*announce), address});
            }
        }
        return Clock::now() >= impl_->end;
    }

    // --- Beacon -----------------------------------------------------------------------------------
    struct Beacon::Impl
    {
        Socket socket{kSearchPort};
        std::function<Announce()> describe;
    };

    Beacon::Beacon(std::function<Announce()> describe) : impl_(std::make_unique<Impl>())
    {
        impl_->describe = std::move(describe);
    }

    Beacon::~Beacon() = default;

    void Beacon::Update()
    {
        for (int i = 0; i < kMostPacketsAtOnce; ++i)
        {
            const auto packet = impl_->socket.Receive();
            if (!packet)
            {
                break;
            }
            if (IsSearch(packet->bytes))
            {
                impl_->socket.Send(packet->from, Encode(impl_->describe()));
            }
        }
    }
}
