// Games through a server where there are none: in place of KeptSignIn.cpp, OnlineSession.cpp, RelayLink.cpp,
// ServerClient.cpp and ServerConnection.cpp. The menu does not offer them there (Server::Available()), so
// nothing else of this is ever reached.

#include <GalaxyEggbert/Net/OnlineSession.hpp>
#include <GalaxyEggbert/Net/ServerClient.hpp>

#include <stdexcept>

namespace GalaxyEggbert::Net
{
    namespace
    {
        [[noreturn]] void Unavailable() { throw std::runtime_error("This version has no games through a server."); }
    }

    std::unique_ptr<OnlineSession> OnlineSession::Host(Server::Client&, const Lan::Properties&, int) { Unavailable(); }
    std::unique_ptr<OnlineSession> OnlineSession::Join(Server::Client&, const std::string&) { Unavailable(); }

    namespace Server
    {
        bool Available() noexcept { return false; }

        class Client::Worker {};
        Client::Client(Address, const std::filesystem::path&) { Unavailable(); }
        Client::~Client() = default;
        Client::State Client::GetState() const { return State::SignedOut; }
        std::string Client::TakeFailure() { return {}; }
        std::string Client::Name() const { return {}; }
        void Client::SignIn(const std::string&, const std::string&) {}
        void Client::SignInAgain() {}
        std::future<std::vector<Game>> Client::Find(const Lan::Properties&) { return {}; }
    }
}
