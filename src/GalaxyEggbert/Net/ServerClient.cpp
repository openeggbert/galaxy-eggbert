#include <GalaxyEggbert/Net/ServerClient.hpp>

#include <GalaxyEggbert/Net/KeptSignIn.hpp>
#include <GalaxyEggbert/Net/ServerConnection.hpp>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string_view>
#include <thread>
#include <utility>

namespace GalaxyEggbert::Net::Server
{
    using Assets::Json;

    namespace
    {
        using Clock = std::chrono::steady_clock;

        constexpr auto kRenewBefore = std::chrono::minutes(5); // the token ends
        constexpr auto kRenewAgainAfter = std::chrono::seconds(30);
        constexpr auto kFarewell = std::chrono::seconds(2);
        constexpr std::string_view kSignedOut = "UNAUTHENTICATED";
        constexpr std::string_view kDoneBefore = "DUPLICATE_REQUEST";
        constexpr std::string_view kRefresh = "auth.refresh"; // its token is good for once: no second try
        constexpr int kAttempts = 3;
        constexpr auto kTicketAgainAfter = std::chrono::milliseconds(300);
        constexpr int kMostGames = 32; // the server's most at once
    }

    bool Available() noexcept { return true; }

    class Client::Worker
    {
    public:
        Worker(const Address& server, const std::filesystem::path& kept);
        ~Worker();
        Worker(const Worker&) = delete;
        Worker& operator=(const Worker&) = delete;

        // --- For the game's thread ------------------------------------------------------------------
        using Work = std::move_only_function<void()>;
        void Enqueue(Work work);
        // @p ask is done by the thread; what it returns or throws is the future's.
        template <class Ask>
        auto Later(Ask ask) -> std::future<std::invoke_result_t<Ask>>
        {
            std::packaged_task<std::invoke_result_t<Ask>()> task(std::move(ask));
            auto answer = task.get_future();
            Enqueue([task = std::move(task)]() mutable { task(); });
            return answer;
        }
        void BeginSignIn(Work work);
        [[nodiscard]] State GetState() const;
        [[nodiscard]] std::string TakeFailure();
        [[nodiscard]] std::string Name() const;

        // --- For the work ---------------------------------------------------------------------------
        using Arguments = std::function<std::string(const std::string& token)>;
        [[nodiscard]] Json Request(std::string_view operation, const std::string& arguments, const std::string& token);
        // As this player: with his token, renewed when it is not good any more.
        [[nodiscard]] Json RequestAs(std::string_view operation, const Arguments& arguments);
        [[nodiscard]] Entered Enter(Game game); // a game he is in already
        [[nodiscard]] Entered Join(const std::string& game);
        void Leave(const std::string& game);
        void SignIn(const std::string& account, const std::string& password);
        void SignInAsKept();

    private:
        void Run(std::stop_token stop);
        void Accept(const Server::SignIn& signIn);
        void Renew(const std::string& refreshToken);
        void SignOut(std::string_view why);

        // The thread's own.
        const std::string server_; // whose the kept token is
        std::stop_source giveUp_;  // before the connection, which looks at it
        HttpsConnection https_;
        KeptSignIn kept_;
        std::string token_;
        std::string refreshToken_;
        Clock::time_point renew_ = Clock::time_point::max();

        // Both threads', by turns.
        mutable std::mutex mutex_;
        std::condition_variable_any changed_;
        std::deque<Work> work_;
        bool ended_ = false;
        State state_ = State::SigningIn;
        std::string failure_;
        std::string name_;

        std::jthread thread_; // the last: it uses all of the above
    };

    Client::Worker::Worker(const Address& server, const std::filesystem::path& kept)
        : server_(server.control), https_(server, giveUp_.get_token()), kept_(kept),
          thread_([this](std::stop_token stop) { Run(std::move(stop)); })
    {
    }

    Client::Worker::~Worker()
    {
        thread_.request_stop();
        // The thread does what is left and ends by itself; a server that does not answer is not waited for.
        std::unique_lock lock(mutex_);
        if (!changed_.wait_for(lock, kFarewell, [this] { return ended_; }))
        {
            giveUp_.request_stop();
        }
    }

    // --- The thread -------------------------------------------------------------------------------
    void Client::Worker::Enqueue(Work work)
    {
        {
            const std::scoped_lock lock(mutex_);
            work_.push_back(std::move(work));
        }
        changed_.notify_all();
    }

    void Client::Worker::Run(std::stop_token stop)
    {
        SignInAsKept();
        std::unique_lock lock(mutex_);
        while (true)
        {
            const auto somethingToDo = [this] { return !work_.empty(); };
            if (renew_ == Clock::time_point::max())
            {
                changed_.wait(lock, stop, somethingToDo);
            }
            else
            {
                changed_.wait_until(lock, stop, renew_, somethingToDo);
            }
            if (!work_.empty())
            {
                Work work = std::move(work_.front());
                work_.pop_front();
                lock.unlock();
                work();
                lock.lock();
            }
            else if (stop.stop_requested())
            {
                break;
            }
            else if (Clock::now() >= renew_)
            {
                lock.unlock();
                Renew(refreshToken_);
                lock.lock();
            }
        }
        ended_ = true;
        changed_.notify_all();
    }

    Json Client::Worker::Request(std::string_view operation, const std::string& arguments, const std::string& token)
    {
        for (int attempt = 1;; ++attempt)
        {
            const std::string id = NewRequestId();
            const std::string request = EncodeRequest(id, operation, arguments, token);
            try
            {
                try
                {
                    return DecodeAnswer(https_.Post(request), id);
                }
                catch (const Error& error)
                {
                    if (error.Code() != kConnectionLost)
                    {
                        throw;
                    }
                }
                // Whether it was done nobody knows here; the server does, by the number: it does it once only.
                return DecodeAnswer(https_.Post(request), id);
            }
            catch (const Error& error)
            {
                // Done, but the answer held a secret, and those the server does not keep: there is another one.
                if (error.Code() != kDoneBefore || operation == kRefresh || attempt == kAttempts)
                {
                    throw;
                }
            }
        }
    }

    Json Client::Worker::RequestAs(std::string_view operation, const std::function<std::string(const std::string& token)>& arguments)
    {
        if (token_.empty())
        {
            throw Error(kSignedOut);
        }
        try
        {
            return Request(operation, arguments(token_), token_);
        }
        catch (const Error& error)
        {
            if (error.Code() != kSignedOut)
            {
                throw;
            }
        }
        Renew(refreshToken_);
        if (token_.empty())
        {
            throw Error(kSignedOut);
        }
        return Request(operation, arguments(token_), token_);
    }

    // --- Signing in -------------------------------------------------------------------------------
    void Client::Worker::Accept(const Server::SignIn& signIn)
    {
        token_ = signIn.token;
        refreshToken_ = signIn.refreshToken;
        renew_ = Clock::now() + std::max<Clock::duration>(std::chrono::seconds(signIn.seconds) - kRenewBefore, kRenewAgainAfter);
        kept_.Save(server_, signIn.refreshToken);
        const std::scoped_lock lock(mutex_);
        state_ = State::SignedIn;
        failure_.clear();
        name_ = signIn.name;
    }

    void Client::Worker::SignOut(std::string_view why)
    {
        token_.clear();
        refreshToken_.clear();
        renew_ = Clock::time_point::max();
        const std::scoped_lock lock(mutex_);
        state_ = State::SignedOut;
        failure_ = why;
    }

    void Client::Worker::Renew(const std::string& refreshToken)
    {
        if (refreshToken.empty())
        {
            SignOut({});
            return;
        }
        try
        {
            Accept(DecodeSignIn(Request(kRefresh, RefreshArguments(refreshToken), {})));
        }
        catch (const Error& error)
        {
            if (!error.Passing())
            {
                kept_.Save(server_, {});
                SignOut({}); // too long ago, or the account is gone: he signs in again
            }
            else if (token_.empty())
            {
                SignOut(error.Code()); // at the start; what is kept is for the next one
            }
            else
            {
                renew_ = Clock::now() + kRenewAgainAfter;
            }
        }
    }

    void Client::Worker::BeginSignIn(Work work)
    {
        {
            const std::scoped_lock lock(mutex_);
            state_ = State::SigningIn;
            failure_.clear();
        }
        Enqueue(std::move(work));
    }

    void Client::Worker::SignInAsKept() { Renew(kept_.Load(server_)); }

    void Client::Worker::SignIn(const std::string& account, const std::string& password)
    {
        try
        {
            Accept(DecodeSignIn(Request("auth.login", LoginArguments(account, password), {})));
        }
        catch (const Error& error)
        {
            SignOut(error.Code());
        }
    }

    Client::State Client::Worker::GetState() const
    {
        const std::scoped_lock lock(mutex_);
        return state_;
    }

    std::string Client::Worker::TakeFailure()
    {
        const std::scoped_lock lock(mutex_);
        return std::exchange(failure_, {});
    }

    std::string Client::Worker::Name() const
    {
        const std::scoped_lock lock(mutex_);
        return name_;
    }

    // --- Games ------------------------------------------------------------------------------------
    Client::Entered Client::Worker::Enter(Game game)
    {
        for (int attempt = 1;; ++attempt)
        {
            try
            {
                RelayTicket ticket = DecodeRelayTicket(RequestAs(
                    "sessions.relayTicket", [&](const std::string& token) { return EnterArguments(game.id, token); }));
                return {std::move(game), std::move(ticket)};
            }
            catch (const Error& error)
            {
                if (!error.Passing() || attempt == kAttempts)
                {
                    Leave(game.id); // in it, but with no way to the others
                    throw;
                }
            }
            std::this_thread::sleep_for(kTicketAgainAfter);
        }
    }

    Client::Entered Client::Worker::Join(const std::string& game)
    {
        try
        {
            return Enter(DecodeOwnGame(
                RequestAs("sessions.join", [&](const std::string& token) { return EnterArguments(game, token); })));
        }
        catch (const Error& error)
        {
            if (error.Code() == kConnectionLost)
            {
                Leave(game); // perhaps in it: he would only take a place there
            }
            throw;
        }
    }

    void Client::Worker::Leave(const std::string& game)
    {
        try
        {
            (void)RequestAs("sessions.leave", [&](const auto&) { return GameArguments(game); });
        }
        catch (const Error&)
        {
            // The server finds out by itself.
        }
    }

    // --- What the game asks -----------------------------------------------------------------------
    Client::Client(Address server, const std::filesystem::path& kept)
        : server_(std::move(server)), worker_(std::make_unique<Worker>(server_, kept))
    {
    }

    Client::~Client() = default;

    Client::State Client::GetState() const { return worker_->GetState(); }
    std::string Client::TakeFailure() { return worker_->TakeFailure(); }
    std::string Client::Name() const { return worker_->Name(); }

    void Client::SignIn(const std::string& account, const std::string& password)
    {
        worker_->BeginSignIn([worker = worker_.get(), account, password] { worker->SignIn(account, password); });
    }

    void Client::SignInAgain()
    {
        worker_->BeginSignIn([worker = worker_.get()] { worker->SignInAsKept(); });
    }

    std::future<std::vector<Game>> Client::Find(const Lan::Properties& wanted)
    {
        return worker_->Later([worker = worker_.get(), wanted] {
            return DecodeGames(worker->RequestAs("sessions.find", [&](const auto&) { return FindArguments(wanted, kMostGames); }));
        });
    }

    std::future<Client::Entered> Client::Create(const Lan::Properties& properties, int mostPlayers)
    {
        return worker_->Later([worker = worker_.get(), properties, mostPlayers] {
            return worker->Enter(DecodeOwnGame(worker->RequestAs(
                "sessions.create", [&](const std::string& token) { return CreateArguments(properties, mostPlayers, token); })));
        });
    }

    std::future<Client::Entered> Client::Join(const std::string& game)
    {
        return worker_->Later([worker = worker_.get(), game] { return worker->Join(game); });
    }

    std::future<Game> Client::Look(const std::string& game, bool renew)
    {
        return worker_->Later([worker = worker_.get(), game, renew] {
            return DecodeOwnGame(
                worker->RequestAs(renew ? "sessions.touch" : "sessions.get", [&](const auto&) { return GameArguments(game); }));
        });
    }

    std::future<Game> Client::SetState(const Game& game, Lan::State state)
    {
        return worker_->Later([worker = worker_.get(), game, state] {
            return DecodeOwnGame(worker->RequestAs("sessions.update", [&](const auto&) { return StateArguments(game, state); }));
        });
    }

    std::future<RelayTicket> Client::Ticket(const std::string& game)
    {
        return worker_->Later([worker = worker_.get(), game] {
            return DecodeRelayTicket(worker->RequestAs(
                "sessions.relayTicket", [&](const std::string& token) { return EnterArguments(game, token); }));
        });
    }

    void Client::Leave(const std::string& game)
    {
        worker_->Enqueue([worker = worker_.get(), game] { worker->Leave(game); });
    }

    void Client::Leave(std::future<Entered> entering)
    {
        // After it in the thread's queue: it has its answer by then.
        worker_->Enqueue([worker = worker_.get(), entering = std::move(entering)]() mutable {
            try
            {
                worker->Leave(entering.get().game.id);
            }
            catch (const Error&)
            {
                // Never in it.
            }
        });
    }
}
