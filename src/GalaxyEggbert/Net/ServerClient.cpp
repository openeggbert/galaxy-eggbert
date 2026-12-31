#include <GalaxyEggbert/Net/ServerClient.hpp>

#include <GalaxyEggbert/Net/KeptSignIn.hpp>
#include <GalaxyEggbert/Net/ServerConnection.hpp>

#include <chrono>
#include <optional>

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
        constexpr int kMostGames = 32; // the server's most at once
    }

    bool Available() noexcept { return true; }

    // What the thread has of its own.
    struct Client::Session
    {
        Session(const Address& server, const std::filesystem::path& file) : https(server, giveUp.get_token()), kept(file) {}

        std::stop_source giveUp; // before the connection, which looks at it
        HttpsConnection https;
        KeptSignIn kept;
        std::string token;
        std::string refreshToken;
        Clock::time_point renew = Clock::time_point::max();
    };

    Client::Client(Address server, std::filesystem::path kept)
        : server_(std::move(server)), keptFile_(std::move(kept)), session_(std::make_unique<Session>(server_, keptFile_)),
          thread_([this](std::stop_token stop) { Run(std::move(stop)); })
    {
    }

    Client::~Client()
    {
        thread_.request_stop();
        // The thread does what is left and ends by itself; a server that does not answer is not waited for.
        std::unique_lock lock(mutex_);
        if (!changed_.wait_for(lock, kFarewell, [this] { return session_ == nullptr; }))
        {
            session_->giveUp.request_stop();
        }
    }

    // --- The thread -------------------------------------------------------------------------------
    void Client::Enqueue(Work work)
    {
        {
            const std::scoped_lock lock(mutex_);
            work_.push_back(std::move(work));
        }
        changed_.notify_all();
    }

    void Client::Run(std::stop_token stop)
    {
        Renew(session_->kept.Load(server_.control));
        std::unique_lock lock(mutex_);
        while (true)
        {
            const auto somethingToDo = [this] { return !work_.empty(); };
            const auto renew = session_->renew;
            if (renew == Clock::time_point::max())
            {
                changed_.wait(lock, stop, somethingToDo);
            }
            else
            {
                changed_.wait_until(lock, stop, renew, somethingToDo);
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
            else if (Clock::now() >= session_->renew)
            {
                lock.unlock();
                Renew(session_->refreshToken);
                lock.lock();
            }
        }
        session_.reset();
        changed_.notify_all();
    }

    Json Client::Request(std::string_view operation, const std::string& arguments, const std::string& token)
    {
        const std::string id = NewRequestId();
        const std::string request = EncodeRequest(id, operation, arguments, token);
        try
        {
            return DecodeAnswer(session_->https.Post(request), id);
        }
        catch (const Error& error)
        {
            if (error.Code() != kConnectionLost)
            {
                throw;
            }
        }
        // Whether it was done nobody knows here; the server does, by the number: it does it once only.
        return DecodeAnswer(session_->https.Post(request), id);
    }

    Json Client::RequestAs(std::string_view operation, const std::function<std::string(const std::string& token)>& arguments)
    {
        if (session_->token.empty())
        {
            throw Error(kSignedOut);
        }
        try
        {
            return Request(operation, arguments(session_->token), session_->token);
        }
        catch (const Error& error)
        {
            if (error.Code() != kSignedOut)
            {
                throw;
            }
        }
        Renew(session_->refreshToken);
        if (session_->token.empty())
        {
            throw Error(kSignedOut);
        }
        return Request(operation, arguments(session_->token), session_->token);
    }

    // --- Signing in -------------------------------------------------------------------------------
    void Client::Accept(const Server::SignIn& signIn)
    {
        session_->token = signIn.token;
        session_->refreshToken = signIn.refreshToken;
        session_->renew = Clock::now() + std::max<Clock::duration>(std::chrono::seconds(signIn.seconds) - kRenewBefore, kRenewAgainAfter);
        session_->kept.Save(server_.control, signIn.refreshToken);
        const std::scoped_lock lock(mutex_);
        state_ = State::SignedIn;
        failure_.clear();
        name_ = signIn.name;
    }

    void Client::SignOut(std::string_view why)
    {
        session_->token.clear();
        session_->refreshToken.clear();
        session_->renew = Clock::time_point::max();
        const std::scoped_lock lock(mutex_);
        state_ = State::SignedOut;
        failure_ = why;
    }

    void Client::Renew(const std::string& refreshToken)
    {
        if (refreshToken.empty())
        {
            SignOut({});
            return;
        }
        try
        {
            Accept(DecodeSignIn(Request("auth.refresh", RefreshArguments(refreshToken), {})));
        }
        catch (const Error& error)
        {
            if (!error.Passing())
            {
                session_->kept.Save(server_.control, {});
                SignOut({}); // too long ago, or the account is gone: he signs in again
            }
            else if (session_->token.empty())
            {
                SignOut(error.Code()); // at the start; what is kept is for the next one
            }
            else
            {
                session_->renew = Clock::now() + kRenewAgainAfter;
            }
        }
    }

    void Client::BeginSignIn(Work work)
    {
        {
            const std::scoped_lock lock(mutex_);
            state_ = State::SigningIn;
            failure_.clear();
        }
        Enqueue(std::move(work));
    }

    void Client::SignInAgain()
    {
        BeginSignIn([this] { Renew(session_->kept.Load(server_.control)); });
    }

    void Client::SignIn(std::string account, std::string password)
    {
        BeginSignIn([this, account = std::move(account), password = std::move(password)] {
            try
            {
                Accept(DecodeSignIn(Request("auth.login", LoginArguments(account, password), {})));
            }
            catch (const Error& error)
            {
                SignOut(error.Code());
            }
        });
    }

    Client::State Client::GetState() const
    {
        const std::scoped_lock lock(mutex_);
        return state_;
    }

    std::string Client::TakeFailure()
    {
        const std::scoped_lock lock(mutex_);
        return std::exchange(failure_, {});
    }

    std::string Client::Name() const
    {
        const std::scoped_lock lock(mutex_);
        return name_;
    }

    // --- Games ------------------------------------------------------------------------------------
    std::future<std::vector<Game>> Client::Find(const Lan::Properties& wanted)
    {
        return Later([this, wanted] {
            return DecodeGames(RequestAs("sessions.find", [&](const auto&) { return FindArguments(wanted, kMostGames); }));
        });
    }

    Client::Entered Client::Enter(Game game)
    {
        try
        {
            RelayTicket ticket = DecodeRelayTicket(
                RequestAs("sessions.relayTicket", [&](const std::string& token) { return EnterArguments(game.id, token); }));
            return {std::move(game), std::move(ticket)};
        }
        catch (const Error&)
        {
            Leave(game.id); // in it, but with no way to the others
            throw;
        }
    }

    std::future<Client::Entered> Client::Create(const Lan::Properties& properties, int mostPlayers)
    {
        return Later([this, properties, mostPlayers] {
            return Enter(DecodeOwnGame(RequestAs(
                "sessions.create", [&](const std::string& token) { return CreateArguments(properties, mostPlayers, token); })));
        });
    }

    std::future<Client::Entered> Client::Join(const std::string& game)
    {
        return Later([this, game] {
            return Enter(DecodeOwnGame(
                RequestAs("sessions.join", [&](const std::string& token) { return EnterArguments(game, token); })));
        });
    }

    std::future<Game> Client::Look(const std::string& game, bool renew)
    {
        return Later([this, game, renew] {
            return DecodeOwnGame(
                RequestAs(renew ? "sessions.touch" : "sessions.get", [&](const auto&) { return GameArguments(game); }));
        });
    }

    std::future<Game> Client::SetState(const Game& game, Lan::State state)
    {
        return Later([this, game, state] {
            return DecodeOwnGame(RequestAs("sessions.update", [&](const auto&) { return StateArguments(game, state); }));
        });
    }

    std::future<RelayTicket> Client::Ticket(const std::string& game)
    {
        return Later([this, game] {
            return DecodeRelayTicket(
                RequestAs("sessions.relayTicket", [&](const std::string& token) { return EnterArguments(game, token); }));
        });
    }

    void Client::Leave(const std::string& game)
    {
        Enqueue([this, game] {
            try
            {
                (void)RequestAs("sessions.leave", [&](const auto&) { return GameArguments(game); });
            }
            catch (const Error&)
            {
                // The server finds out by itself.
            }
        });
    }

    void Client::Leave(std::future<Entered> entering)
    {
        // After it in the thread's queue: it has its answer by then.
        Enqueue([this, entering = std::move(entering)]() mutable {
            try
            {
                Leave(entering.get().game.id);
            }
            catch (const Error&)
            {
                // Never in it.
            }
        });
    }
}
