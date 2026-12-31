#include <GalaxyEggbert/Net/RelayLink.hpp>

#include <GalaxyEggbert/Net/Enet.hpp>
#include <GalaxyEggbert/Net/ServerConnection.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <deque>
#include <optional>
#include <utility>

namespace GalaxyEggbert::Net::Server
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        constexpr auto kGreetingTime = std::chrono::seconds(5);
        constexpr auto kSendTime = std::chrono::seconds(5); // for one datagram; longer, and the connection is dead
        constexpr std::uint32_t kWaitMilliseconds = 10;
        constexpr std::size_t kMostWaiting = 64;            // datagrams; ENet sends again what matters
        constexpr int kMostFromOnePort = 16;                // before the others' turn
        constexpr int kMostFromRelay = 512;                 // as many as it takes from one player in a second

        // The relay closes the connection of one who sends more than 512 messages or 1 MiB a second.
        class Pace
        {
        public:
            [[nodiscard]] bool Allows(std::size_t size)
            {
                const auto now = Clock::now();
                while (!sent_.empty() && now - sent_.front().first >= std::chrono::seconds(1))
                {
                    bytes_ -= sent_.front().second;
                    sent_.pop_front();
                }
                if (sent_.size() >= 500 || bytes_ + size > 1000000)
                {
                    return false;
                }
                sent_.emplace_back(now, size);
                bytes_ += size;
                return true;
            }

        private:
            std::deque<std::pair<Clock::time_point, std::size_t>> sent_;
            std::size_t bytes_ = 0;
        };

        // One datagram on its way to the relay.
        struct Outgoing
        {
            Lan::Bytes frame;
            std::size_t sent = 0;
            std::optional<Clock::time_point> since; // its first byte went
        };

        std::span<const std::uint8_t> BytesOf(const std::string& text)
        {
            return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()};
        }

        // Shows the relay our ticket and waits until it lets us in.
        void Greet(WebSocket& socket, const RelayTicket& ticket, const std::stop_token& stop)
        {
            const auto end = Clock::now() + kGreetingTime;
            const auto pause = [&] {
                if (stop.stop_requested() || Clock::now() > end)
                {
                    throw Error(kConnectionLost);
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            };
            const std::string hello = EncodeRelayHello(ticket);
            for (std::size_t sent = 0; !socket.Send(BytesOf(hello), sent, true);)
            {
                pause();
            }
            std::optional<WebSocket::Message> answer;
            while (!(answer = socket.Receive()))
            {
                pause();
            }
            if (!answer->text || !IsRelayWelcome({reinterpret_cast<const char*>(answer->bytes.data()), answer->bytes.size()}, ticket))
            {
                throw Error(kBadAnswer);
            }
        }
    }

    // A UDP port of this machine that stands for another one.
    class RelayLink::Port
    {
    public:
        explicit Port(std::uint16_t enetPort) : socket_(enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM))
        {
            enet_address_set_host_ip(&enet_, "127.0.0.1");
            ENetAddress address{enet_.host, 0};
            enet_.port = enetPort;
            if (socket_ == ENET_SOCKET_NULL || enet_socket_set_option(socket_, ENET_SOCKOPT_NONBLOCK, 1) != 0 ||
                enet_socket_bind(socket_, &address) != 0 || enet_socket_get_address(socket_, &address) != 0)
            {
                Close();
                throw std::runtime_error("The network could not be started.");
            }
            number_ = address.port;
        }
        ~Port() { Close(); }
        Port(const Port&) = delete;
        Port& operator=(const Port&) = delete;

        [[nodiscard]] std::uint16_t Number() const noexcept { return number_; }
        [[nodiscard]] ENetSocket Socket() const noexcept { return socket_; }

        // The next datagram of ENet's, into @p space; empty when there is none.
        [[nodiscard]] std::span<const std::uint8_t> FromEnet(std::span<std::uint8_t> space) const
        {
            while (true)
            {
                ENetAddress sender{};
                ENetBuffer buffer{};
                buffer.data = space.data();
                buffer.dataLength = space.size();
                const int size = enet_socket_receive(socket_, &sender, &buffer, 1);
                if (size <= 0)
                {
                    return {}; // or it could not be read: as good as lost on the way
                }
                if (sender.host == enet_.host && sender.port == enet_.port)
                {
                    return space.first(static_cast<std::size_t>(size));
                }
            }
        }

        void ToEnet(std::span<const std::uint8_t> datagram) const
        {
            ENetBuffer buffer{};
            buffer.data = const_cast<std::uint8_t*>(datagram.data());
            buffer.dataLength = datagram.size();
            enet_socket_send(socket_, &enet_, &buffer, 1);
        }

    private:
        void Close()
        {
            if (socket_ != ENET_SOCKET_NULL)
            {
                enet_socket_destroy(socket_);
                socket_ = ENET_SOCKET_NULL;
            }
        }

        ENetSocket socket_;
        ENetAddress enet_{};
        std::uint16_t number_ = 0;
    };

    RelayLink::RelayLink(Address server, RelayTicket ticket, std::uint16_t enetPort)
        : server_(std::move(server)), enetPort_(enetPort)
    {
        Lan::StartEnet();
        Start(std::move(ticket));
    }

    RelayLink::~RelayLink() = default;

    void RelayLink::Start(RelayTicket ticket)
    {
        state_ = State::Connecting;
        thread_ = std::jthread([this, ticket = std::move(ticket)](const std::stop_token& stop) {
            try
            {
                Run(ticket, stop);
            }
            catch (const std::exception&)
            {
                // Lost: whoever uses this gets another ticket.
            }
            state_ = State::Failed;
        });
    }

    void RelayLink::Reconnect(RelayTicket ticket)
    {
        if (state_ == State::Failed)
        {
            Start(std::move(ticket));
        }
    }

    // --- The ports --------------------------------------------------------------------------------
    void RelayLink::SetMachines(const std::vector<std::string>& machines)
    {
        const std::scoped_lock lock(mutex_);
        std::erase_if(ports_, [&](const auto& port) { return !std::ranges::contains(machines, port.first); });
        for (const std::string& machine : machines)
        {
            if (!ports_.contains(machine))
            {
                ports_.emplace(machine, std::make_shared<Port>(enetPort_));
            }
        }
    }

    RelayLink::Ports RelayLink::CurrentPorts() const
    {
        const std::scoped_lock lock(mutex_);
        return ports_;
    }

    std::uint16_t RelayLink::PortOf(const std::string& machine) const
    {
        const std::scoped_lock lock(mutex_);
        const auto port = ports_.find(machine);
        return port != ports_.end() ? port->second->Number() : 0;
    }

    std::string RelayLink::MachineAt(std::uint16_t number) const
    {
        const std::scoped_lock lock(mutex_);
        const auto port = std::ranges::find_if(ports_, [number](const auto& one) { return one.second->Number() == number; });
        return port != ports_.end() ? port->first : std::string();
    }

    // --- The thread -------------------------------------------------------------------------------
    void RelayLink::Run(const RelayTicket& ticket, const std::stop_token& stop)
    {
        WebSocket relay(server_, stop);
        Greet(relay, ticket, stop);
        state_ = State::Ready;

        std::deque<Outgoing> waiting;
        Pace pace;
        while (!stop.stop_requested())
        {
            const Ports ports = CurrentPorts(); // they stay open until this turn is over

            // Until something comes, or can go again.
            const auto relaySocket = static_cast<ENetSocket>(relay.Socket());
            ENetSocketSet toRead, toWrite;
            ENET_SOCKETSET_EMPTY(toRead);
            ENET_SOCKETSET_EMPTY(toWrite);
            ENET_SOCKETSET_ADD(toRead, relaySocket);
            ENetSocket highest = relaySocket;
            for (const auto& [machine, port] : ports)
            {
                ENET_SOCKETSET_ADD(toRead, port->Socket());
                highest = std::max(highest, port->Socket());
            }
            if (!waiting.empty() && waiting.front().since)
            {
                ENET_SOCKETSET_ADD(toWrite, relaySocket);
            }
            enet_socketset_select(highest, &toRead, &toWrite, kWaitMilliseconds);

            // From ENet.
            std::array<std::uint8_t, kLargestDatagram> space;
            for (const auto& [machine, port] : ports)
            {
                for (int i = 0; i < kMostFromOnePort; ++i)
                {
                    const auto datagram = port->FromEnet(space);
                    if (datagram.empty())
                    {
                        break;
                    }
                    if (waiting.size() < kMostWaiting)
                    {
                        waiting.push_back({Encode(RelayFrame{machine, datagram}), 0, std::nullopt});
                    }
                }
            }

            // To the relay.
            while (!waiting.empty())
            {
                Outgoing& next = waiting.front();
                if (!next.since)
                {
                    if (!pace.Allows(next.frame.size()))
                    {
                        break;
                    }
                    next.since = Clock::now();
                }
                if (!relay.Send(next.frame, next.sent))
                {
                    if (Clock::now() - *next.since > kSendTime)
                    {
                        throw Error(kConnectionLost);
                    }
                    break;
                }
                waiting.pop_front();
            }

            // From the relay: not without end, or one that never stops talking would keep us here.
            for (int i = 0; i < kMostFromRelay; ++i)
            {
                const auto message = relay.Receive();
                if (!message)
                {
                    break;
                }
                const auto frame = message->text ? std::nullopt : DecodeRelayFrame(message->bytes);
                if (!frame)
                {
                    throw Error(kBadAnswer);
                }
                const auto port = ports.find(frame->machine);
                if (port != ports.end())
                {
                    port->second->ToEnet(frame->datagram);
                }
                else
                {
                    stranger_ = true;
                }
            }
        }
    }
}
