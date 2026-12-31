#pragma once

#include <GalaxyEggbert/Net/ServerProtocol.hpp>

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace GalaxyEggbert::Net::Server
{
    // Carries ENet's datagrams through a server's relay, so that ENet need not know of it.
    //
    // Every other machine of the game gets a UDP port here, on this machine only (127.0.0.1). ENet talks to
    // that port as if the other machine were there; a thread of this class passes the datagrams on to the
    // relay and puts those that come from it in front of ENet, out of the same port.
    class RelayLink
    {
    public:
        // @p enetPort is ENet's own. Starts connecting. Throws std::runtime_error when this machine has no
        // network at all.
        RelayLink(Address server, RelayTicket ticket, std::uint16_t enetPort);
        ~RelayLink();
        RelayLink(const RelayLink&) = delete;
        RelayLink& operator=(const RelayLink&) = delete;

        enum class State
        {
            Connecting,
            Ready,
            Failed, // or lost: Reconnect() with another ticket
        };
        [[nodiscard]] State GetState() const noexcept { return state_; }
        void Reconnect(RelayTicket ticket);

        // The other machines of the game. Each keeps its port as long as it is among them.
        void SetMachines(const std::vector<std::string>& machines);
        [[nodiscard]] std::uint16_t PortOf(const std::string& machine) const; // 0: not among them
        [[nodiscard]] std::string MachineAt(std::uint16_t port) const;        // empty: none
        // Whether something came from a machine not among them, since the last call: the game has a newcomer.
        [[nodiscard]] bool TakeStranger() noexcept { return stranger_.exchange(false); }

    private:
        class Port;
        using Ports = std::map<std::string, std::shared_ptr<Port>>;

        void Start(RelayTicket ticket);
        void Run(const RelayTicket& ticket, const std::stop_token& stop);
        [[nodiscard]] Ports CurrentPorts() const;

        const Address server_;
        const std::uint16_t enetPort_;
        mutable std::mutex mutex_;
        Ports ports_; // guarded by mutex_
        std::atomic<State> state_{State::Connecting};
        std::atomic<bool> stranger_{false};
        std::jthread thread_; // the last: it uses all of the above
    };
}
