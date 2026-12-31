#pragma once

#include <GalaxyEggbert/Net/ServerProtocol.hpp>

#include <deque>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <condition_variable>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace GalaxyEggbert::Net::Server
{
    // Whether this version can play through a server. Not on the web and not on Android, nor could the
    // released versions there (OnlineUnavailable.cpp stands there for what needs libcurl).
    [[nodiscard]] bool Available() noexcept;

    class HttpsConnection;

    // This player at a server: signs in, stays signed in, and asks the server what the game wants to
    // know. A thread of its own does it, one thing after another; nothing here waits.
    //
    // What is asked gives a std::future: get() it once it is ready. It throws Error when the server
    // refused or did not answer; the code "UNAUTHENTICATED" says that this player is signed out.
    class Client
    {
    public:
        // Whoever was signed in at @p server when the game ran last, by the file @p kept, is signed in again.
        Client(Address server, std::filesystem::path kept);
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
        void SignIn(std::string account, std::string password);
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
        // The rest is the thread's own, but for what mutex_ guards.
        using Work = std::move_only_function<void()>;

        template <class Ask>
        auto Later(Ask ask) -> std::future<std::invoke_result_t<Ask>>
        {
            std::packaged_task<std::invoke_result_t<Ask>()> task(std::move(ask));
            auto answer = task.get_future();
            Enqueue([task = std::move(task)]() mutable { task(); });
            return answer;
        }
        void Enqueue(Work work);
        void BeginSignIn(Work work);
        void Run(std::stop_token stop);

        [[nodiscard]] Assets::Json Request(std::string_view operation, const std::string& arguments, const std::string& token);
        // As this player: with his token, renewed when it is not good any more.
        [[nodiscard]] Assets::Json RequestAs(std::string_view operation,
                                             const std::function<std::string(const std::string& token)>& arguments);
        [[nodiscard]] Entered Enter(Game game);
        void Accept(const Server::SignIn& signIn);
        void Renew(const std::string& refreshToken);
        void SignOut(std::string_view why);

        const Address server_;
        const std::filesystem::path keptFile_;

        mutable std::mutex mutex_;
        std::condition_variable_any changed_;
        std::deque<Work> work_;
        State state_ = State::SigningIn;
        std::string failure_;
        std::string name_;

        struct Session;
        std::unique_ptr<Session> session_;

        std::jthread thread_; // the last: it uses all of the above
    };
}
