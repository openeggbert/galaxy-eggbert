#pragma once

#include <GalaxyEggbert/Net/ServerProtocol.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <vector>

// The connections to a server for games on the internet, made with libcurl. Both check that the server is
// the one its certificate says. They wait for the network, so each is for a thread of its own; a stop
// asked of @p stop ends the waiting. They throw Error (ServerProtocol.hpp).
//
// GALAXY_NET_CERTIFICATES names a file with the certificates to trust instead of the system's, for tests
// with a server that has none from an authority.
namespace GalaxyEggbert::Net::Server
{
    // Asks one thing after another over HTTPS. The connection is kept between them.
    class HttpsConnection
    {
    public:
        HttpsConnection(const Address& server, std::stop_token stop);
        ~HttpsConnection();
        HttpsConnection(const HttpsConnection&) = delete;
        HttpsConnection& operator=(const HttpsConnection&) = delete;

        // The answer's text to @p request. kNoConnection: it surely did not arrive; kConnectionLost: it may have.
        [[nodiscard]] std::string Post(const std::string& request);
        // How long an answer may take from now on; 10 seconds unless this says otherwise.
        void SetLongestWait(int seconds) noexcept { seconds_ = seconds; }

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
        int seconds_ = 10;
    };

    // A connection over which either side sends messages whenever it likes.
    class WebSocket
    {
    public:
        struct Message
        {
            bool text = false;
            std::vector<std::uint8_t> bytes;
        };

        WebSocket(const Address& server, std::stop_token stop); // connects: 5 seconds at most
        ~WebSocket();
        WebSocket(const WebSocket&) = delete;
        WebSocket& operator=(const WebSocket&) = delete;

        // Sends as much of @p message as goes now, from byte @p sent on, and moves @p sent. True once all
        // of it is away. The same message has to go on until then.
        [[nodiscard]] bool Send(std::span<const std::uint8_t> message, std::size_t& sent, bool text = false);
        // The next message that has come whole; nullopt when there is none just now.
        [[nodiscard]] std::optional<Message> Receive();
        // The system's socket, to wait for with others.
        [[nodiscard]] std::uintptr_t Socket() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
    };
}
