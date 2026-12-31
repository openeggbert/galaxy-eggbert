#pragma once

#include <GalaxyEggbert/Net/ServerProtocol.hpp>

#include <filesystem>
#include <future>
#include <memory>
#include <string>
#include <vector>

namespace GalaxyEggbert::Net::Server
{
    // Whether this version can play through a server. Not on the web and not on Android, nor could the
    // released versions there (OnlineUnavailable.cpp stands there for what needs libcurl).
    [[nodiscard]] bool Available() noexcept;

    // This player at a server: signs in, stays signed in, and asks the server what the game wants to
    // know. A thread of its own does it, one thing after another; nothing here waits.
    //
    // What is asked gives a std::future: get() it once it is ready. It throws Error when the server
    // refused or did not answer; the code "UNAUTHENTICATED" says that this player is signed out.
    class Client
    {
    public:
        // Whoever was signed in at @p server when the game ran last, by the file @p kept, is signed in again.
        Client(Address server, const std::filesystem::path& kept);
        // What was asked last still goes out: 2 seconds at most, when the server does not answer.
        ~Client();
        Client(const Client&) = delete;
        Client& operator=(const Client&) = delete;

        enum class State
        {
            SignedOut,
            SigningIn,
            SignedIn,
        };
        [[nodiscard]] State GetState() const;
        [[nodiscard]] const Address& Server() const noexcept { return server_; }
        void SignIn(const std::string& account, const std::string& password);
        void SignInAgain(); // by what is kept; SignedOut without a failure when nothing is
        // Why the last attempt did not work out, an Error's code; once. Empty: nothing went wrong.
        [[nodiscard]] std::string TakeFailure();
        // The name the others see; empty before the first sign-in.
        [[nodiscard]] std::string Name() const;

        // The games one could join, of these properties (those that are set).
        [[nodiscard]] std::future<std::vector<Game>> Find(const Lan::Properties& wanted);

        // Into a game: what it is, and the way into its relay.
        struct Entered
        {
            Game game;
            RelayTicket ticket;
        };
        [[nodiscard]] std::future<Entered> Create(const Lan::Properties& properties, int mostPlayers);
        [[nodiscard]] std::future<Entered> Join(const std::string& game);

        // The game this machine is in, as it is now. The server forgets a machine that did not @p renew its
        // place for 90 seconds.
        [[nodiscard]] std::future<Game> Look(const std::string& game, bool renew);
        [[nodiscard]] std::future<Game> SetState(const Game& game, Lan::State state); // the host's
        [[nodiscard]] std::future<RelayTicket> Ticket(const std::string& game);
        void Leave(const std::string& game);
        // Out again, should @p entering work out after all.
        void Leave(std::future<Entered> entering);

    private:
        class Worker; // the thread
        const Address server_;
        std::unique_ptr<Worker> worker_;
    };
}
