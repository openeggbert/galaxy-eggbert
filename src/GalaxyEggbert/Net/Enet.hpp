#pragma once

// ENet (third_party/enet) for the .cpp files of this folder only: it brings the system's network
// headers along, which no other part of the game should see.

#include <GalaxyEggbert/Net/LanProtocol.hpp>

#include <enet/enet.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>

namespace GalaxyEggbert::Net::Lan
{
    // Before anything else of ENet; any number of times.
    inline void StartEnet()
    {
        struct Library
        {
            Library()
            {
                if (enet_initialize() != 0)
                {
                    throw std::runtime_error("The network could not be started.");
                }
            }
            ~Library() { enet_deinitialize(); }
        };
        static const Library library;
    }

    inline std::string AddressText(const ENetAddress& address)
    {
        char text[64] = {};
        return enet_address_get_host_ip(&address, text, sizeof text) == 0 ? text : std::string();
    }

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

    // A connection's two channels. On a local network everything goes over the first (the second was for
    // speech); through a server the second is for what may be lost.
    inline constexpr std::size_t kChannels = 2;
    inline constexpr std::size_t kLargestPacket = 128 * 1024; // the game's own are a few kilobytes

    // Why a connection is ended: a number that goes with it.
    inline constexpr std::uint32_t kGoodbye = 0;
    inline constexpr std::uint32_t kRemoved = 0x524D5648;     // "RMVH"
    inline constexpr std::uint32_t kNotJoinable = 0x4A4E4F54; // "JNOT"

    inline void SendTo(ENetPeer* peer, const Bytes& bytes, bool reliable = true, std::uint8_t channel = 0)
    {
        const std::uint32_t flags = reliable ? ENET_PACKET_FLAG_RELIABLE : ENET_PACKET_FLAG_UNSEQUENCED;
        PacketPointer packet(enet_packet_create(bytes.data(), bytes.size(), flags));
        if (packet != nullptr && enet_peer_send(peer, channel, packet.get()) == 0)
        {
            (void)packet.release(); // ENet's from now on
        }
    }

    // Says goodbye to everyone connected, so that what was sent last still arrives, and waits for them
    // @p milliseconds at most.
    inline void Disconnect(ENetHost* host, std::uint32_t milliseconds)
    {
        const std::span<ENetPeer> peers(host->peers, host->peerCount);
        for (ENetPeer& peer : peers)
        {
            enet_peer_disconnect_later(&peer, kGoodbye);
        }
        const auto connected = [](const ENetPeer& peer) { return peer.state != ENET_PEER_STATE_DISCONNECTED; };
        const std::uint32_t start = enet_time_get();
        ENetEvent event{};
        while (std::ranges::any_of(peers, connected) && enet_time_get() - start < milliseconds &&
               enet_host_service(host, &event, 5) >= 0)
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
}
