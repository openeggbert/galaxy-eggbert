#pragma once

// ENet (third_party/enet) for the .cpp files of this folder only: it brings the system's network
// headers along, which no other part of the game should see.

#include <enet/enet.h>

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
}
