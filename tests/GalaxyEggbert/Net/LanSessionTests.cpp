// Network games between sessions of this one program, over the machine's own network address.

#include <GalaxyEggbert/Net/Enet.hpp>
#include <GalaxyEggbert/Net/LanSession.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <functional>
#include <future>
#include <initializer_list>
#include <memory>
#include <random>
#include <stdexcept>
#include <thread>

using namespace GalaxyEggbert::Net::Lan;

namespace
{
    using Pointer = std::unique_ptr<Session>;

    // Updates the sessions until @p done, 5 seconds at most.
    bool UpdateUntil(std::initializer_list<Session*> sessions, const std::function<bool()>& done)
    {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (!done())
        {
            if (std::chrono::steady_clock::now() > end)
            {
                return false;
            }
            for (Session* session : sessions)
            {
                session->Update();
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return true;
    }

    Pointer HostGame()
    {
        return Session::Host("Ann", {}, 4, 0);
    }

    FoundGame Where(const Session& host)
    {
        FoundGame game;
        game.announce.port = host.Port();
        game.address = "127.0.0.1";
        return game;
    }

    // Joining waits for the host's answer: it runs beside, while @p host is updated here.
    Pointer JoinGame(const std::string& name, Session& host)
    {
        auto joining = std::async(std::launch::async, [&, game = Where(host)] { return Session::Join(name, game); });
        while (joining.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready)
        {
            host.Update();
        }
        return joining.get();
    }

    std::vector<std::string> Names(const std::vector<Player>& players)
    {
        std::vector<std::string> names;
        for (const Player& player : players)
        {
            names.push_back(player.name);
        }
        return names;
    }

    using Strings = std::vector<std::string>;

    // A program that is not the game: whatever it likes, over the same connection. As @p port of its own when
    // it plays the host, otherwise 0.
    class Stranger
    {
    public:
        explicit Stranger(std::uint16_t port = 0)
        {
            StartEnet();
            const ENetAddress address{ENET_HOST_ANY, port};
            enet_.reset(enet_host_create(&address, 4, 2, 0, 0));
        }

        void Connect(std::uint16_t port)
        {
            ENetAddress address{};
            enet_address_set_host_ip(&address, "127.0.0.1");
            address.port = port;
            other_ = enet_host_connect(enet_.get(), &address, 2, 0);
            connected_ = false;
        }

        void Send(const Bytes& bytes)
        {
            if (connected_)
            {
                enet_peer_send(other_, 0, enet_packet_create(bytes.data(), bytes.size(), ENET_PACKET_FLAG_RELIABLE));
            }
        }

        // One of the game's packets as far as its first byte says; the rest is anything.
        void SendNonsense(std::mt19937& random)
        {
            Bytes bytes(1 + random() % 60);
            for (std::uint8_t& byte : bytes)
            {
                byte = static_cast<std::uint8_t>(random() % (random() % 2 == 0 ? 256 : 4));
            }
            constexpr Tag kTags[] = {Tag::Hello, Tag::Welcome, Tag::Joined, Tag::Left, Tag::State, Tag::Settings,
                                     Tag::GameData, Tag{0x05}, Tag{0xFF}};
            bytes.front() = static_cast<std::uint8_t>(kTags[random() % std::size(kTags)]);
            Send(bytes);
        }

        void Update()
        {
            ENetEvent event{};
            while (enet_host_service(enet_.get(), &event, 0) > 0)
            {
                if (event.type == ENET_EVENT_TYPE_CONNECT)
                {
                    other_ = event.peer;
                    connected_ = true;
                }
                else if (event.type == ENET_EVENT_TYPE_DISCONNECT)
                {
                    connected_ = false;
                }
                else if (event.type == ENET_EVENT_TYPE_RECEIVE)
                {
                    ++received;
                    enet_packet_destroy(event.packet);
                }
            }
        }

        [[nodiscard]] bool Connected() const { return connected_; }
        [[nodiscard]] std::uint16_t Port() const { return enet_->address.port; }
        int received = 0;

    private:
        struct Destroy
        {
            void operator()(ENetHost* host) const { enet_host_destroy(host); }
        };
        std::unique_ptr<ENetHost, Destroy> enet_;
        ENetPeer* other_ = nullptr;
        bool connected_ = false;
    };
}

TEST(LanSession, EveryoneKnowsWhoIsThere)
{
    const Pointer ann = HostGame();
    EXPECT_TRUE(ann->IsHost());
    EXPECT_EQ(Names(ann->TakeJoined()), Strings{"Ann"});

    const Pointer ben = JoinGame("Ben", *ann);
    EXPECT_FALSE(ben->IsHost());
    EXPECT_EQ(ben->HostId(), ann->LocalId());
    EXPECT_EQ(Names(ben->TakeJoined()), (Strings{"Ann", "Ben"}));
    EXPECT_EQ(Names(ann->TakeJoined()), Strings{"Ben"});

    const Pointer cid = JoinGame("Cid", *ann);
    EXPECT_EQ(Names(cid->Players()), (Strings{"Ann", "Ben", "Cid"}));
    ASSERT_TRUE(UpdateUntil({ann.get(), ben.get()}, [&] { return ben->Players().size() == 3; }));
    EXPECT_EQ(Names(ben->TakeJoined()), Strings{"Cid"});
    EXPECT_NE(ben->LocalId(), cid->LocalId());
}

TEST(LanSession, NoMoreThanThereArePlaces)
{
    const Pointer ann = Session::Host("Ann", {}, 3, 0);
    // Both ask before either is let in, so both still saw a free place; Ben is in already.
    const Pointer ben = JoinGame("Ben", *ann);
    const auto join = [game = Where(*ann)](const char* name) {
        return std::async(std::launch::async, [game, name]() -> Pointer {
            try
            {
                return Session::Join(name, game);
            }
            catch (const std::runtime_error&)
            {
                return nullptr;
            }
        });
    };
    auto cid = join("Cid");
    auto dan = join("Dan");
    const auto ready = [](const std::future<Pointer>& one) {
        return one.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    };
    ASSERT_TRUE(UpdateUntil({ann.get(), ben.get()}, [&] { return ready(cid) && ready(dan); }));
    const Pointer first = cid.get(), second = dan.get();
    EXPECT_NE(first == nullptr, second == nullptr); // one of them
    EXPECT_EQ(ann->Players().size(), 3u);
}

TEST(LanSession, WhatOneSendsEveryOtherGets)
{
    const Pointer ann = HostGame();
    const Pointer ben = JoinGame("Ben", *ann);
    const Pointer cid = JoinGame("Cid", *ann);
    ASSERT_TRUE(UpdateUntil({ann.get(), ben.get()}, [&] { return ben->Players().size() == 3; }));

    constexpr int kCount = 200;
    const Bytes large(20000, 0x5A); // more than one datagram holds
    for (int i = 0; i < kCount; ++i)
    {
        ben->Send({static_cast<std::uint8_t>(i)}, true);
    }
    ben->Send(large, true);

    std::vector<Session::Received> atAnn, atCid;
    const auto take = [](Session& session, std::vector<Session::Received>& all) {
        for (auto& received : session.TakeReceived())
        {
            all.push_back(std::move(received));
        }
    };
    ASSERT_TRUE(UpdateUntil({ann.get(), ben.get(), cid.get()}, [&] {
        take(*ann, atAnn);
        take(*cid, atCid);
        return atAnn.size() > kCount && atCid.size() > kCount;
    }));
    for (const auto& all : {atAnn, atCid})
    {
        ASSERT_EQ(all.size(), kCount + 1u);
        for (int i = 0; i < kCount; ++i)
        {
            EXPECT_EQ(all[static_cast<std::size_t>(i)].bytes, Bytes{static_cast<std::uint8_t>(i)}); // in order
            EXPECT_EQ(all[static_cast<std::size_t>(i)].sender, ben->LocalId());
        }
        EXPECT_EQ(all.back().bytes, large);
    }
    EXPECT_TRUE(ben->TakeReceived().empty()); // not to himself
}

TEST(LanSession, OneLeavesAndHisNumberIsGivenAgain)
{
    const Pointer ann = HostGame();
    Pointer ben = JoinGame("Ben", *ann);
    const Pointer cid = JoinGame("Cid", *ann);
    const std::uint8_t bensId = ben->LocalId();
    ASSERT_TRUE(UpdateUntil({ann.get(), ben.get()}, [&] { return ben->Players().size() == 3; }));

    ben->Send({7}, true); // his last words still arrive
    ben->Update();
    auto leaving = std::async(std::launch::async, [&ben] { ben.reset(); });
    ASSERT_TRUE(UpdateUntil({ann.get(), cid.get()}, [&] { return cid->Players().size() == 2; }));
    leaving.get();
    EXPECT_EQ(ann->TakeLeft(), std::vector<std::uint8_t>{bensId});
    EXPECT_EQ(cid->TakeLeft(), std::vector<std::uint8_t>{bensId});
    const auto received = cid->TakeReceived();
    ASSERT_EQ(received.size(), 1u);
    EXPECT_EQ(received.front().bytes, Bytes{7});
    EXPECT_FALSE(cid->Ended());

    ann->SetState(State::Playing); // also one who comes back into a match
    const Pointer again = JoinGame("Ben", *ann);
    EXPECT_EQ(again->LocalId(), bensId);
}

TEST(LanSession, TheHostLeaves)
{
    Pointer ann = HostGame();
    const Pointer ben = JoinGame("Ben", *ann);
    auto leaving = std::async(std::launch::async, [&ann] { ann.reset(); });
    ASSERT_TRUE(UpdateUntil({ben.get()}, [&] { return ben->Ended().has_value(); }));
    leaving.get();
    EXPECT_EQ(ben->Ended(), Session::End::HostLeft);
    ben->Send({1}, true); // nobody there any more: nothing happens
    ben->Update();
}

TEST(LanSession, NobodyAtThatPort)
{
    FoundGame game;
    {
        const Pointer gone = HostGame();
        game = Where(*gone);
    }
    EXPECT_THROW((void)Session::Join("Ben", game), std::runtime_error);
}

TEST(LanSession, PortInUse)
{
    const Pointer ann = HostGame();
    EXPECT_THROW((void)Session::Host("Dan", {}, 4, ann->Port()), std::runtime_error);
}

TEST(LanSession, BadNetworkLosesOnlyWhatMayBeLost)
{
    const Pointer ann = HostGame();
    const Pointer ben = JoinGame("Ben", *ann);
    ben->SimulateBadNetwork(1.0, 20.0);
    constexpr std::size_t kCount = 50;
    for (std::size_t i = 0; i < kCount; ++i)
    {
        ben->Send({static_cast<std::uint8_t>(i)}, true);
        ben->Send({99}, false);
    }
    std::vector<Session::Received> received;
    ASSERT_TRUE(UpdateUntil({ann.get(), ben.get()}, [&] {
        for (auto& one : ann->TakeReceived())
        {
            received.push_back(std::move(one));
        }
        return received.size() >= kCount;
    }));
    ASSERT_EQ(received.size(), kCount);
    for (std::size_t i = 0; i < kCount; ++i)
    {
        EXPECT_EQ(received[i].bytes, Bytes{static_cast<std::uint8_t>(i)});
    }
}

TEST(LanSearch, FindsAGameAndWhatItIs)
{
    Properties properties;
    properties[kVersionSlot] = 5;
    properties[kWorldSlot] = 203;
    const Pointer ann = Session::Host("Ann", properties, 4, 0);
    const Pointer ben = JoinGame("Ben", *ann);

    Search search("localhost"); // by several ways, but it is one game
    ASSERT_TRUE(UpdateUntil({ann.get(), ben.get()}, [&] { return search.Update(); }));
    std::vector<FoundGame> ours; // a real game may be going on beside
    for (const FoundGame& game : search.Found())
    {
        if (game.announce.port == ann->Port())
        {
            ours.push_back(game);
        }
    }
    ASSERT_EQ(ours.size(), 1u);
    EXPECT_EQ(ours.front().announce.host, "Ann");
    EXPECT_EQ(ours.front().announce.players, 2);
    EXPECT_EQ(ours.front().announce.freePlaces, 2);
    EXPECT_EQ(ours.front().announce.properties, properties);
    EXPECT_FALSE(ours.front().address.empty());
}

TEST(LanSession, AStrangersNonsenseDoesNotDisturbTheGame)
{
    const Pointer ann = HostGame();
    const Pointer ben = JoinGame("Ben", *ann);
    std::mt19937 random(1);
    int visits = 0;
    {
        Stranger stranger;
        for (int i = 0; i < 1500; ++i)
        {
            if (!stranger.Connected() && i % 20 == 0)
            {
                stranger.Connect(ann->Port()); // the host may have shown him out
                ++visits;
            }
            if (random() % 10 == 0)
            {
                stranger.Send(Encode(Hello{{"Eve"}}));
            }
            stranger.SendNonsense(random);
            stranger.Update();
            ann->Update();
            ben->Update();
        }
        EXPECT_GT(stranger.received, 0); // he was let in at least once, else this shows nothing
    }
    EXPECT_GT(visits, 1);
    EXPECT_FALSE(ann->Ended());
    EXPECT_FALSE(ben->Ended());

    (void)ann->TakeReceived();
    ben->Send({7, 7, 7}, true);
    std::vector<Session::Received> got;
    ASSERT_TRUE(UpdateUntil({ann.get(), ben.get()}, [&] {
        for (auto& message : ann->TakeReceived())
        {
            got.push_back(std::move(message));
        }
        return !got.empty();
    }));
    EXPECT_EQ(got.front().sender, ben->LocalId());
    EXPECT_EQ(got.front().bytes, (Bytes{7, 7, 7}));
}

TEST(LanSession, AHostsNonsenseDoesNotHarmTheGuest)
{
    Stranger host;
    FoundGame game;
    game.address = "127.0.0.1";
    game.announce.port = host.Port();
    auto joining = std::async(std::launch::async, [&] { return Session::Join("Ben", game); });
    bool answered = false;
    while (joining.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready)
    {
        host.Update();
        if (host.received > 0 && !answered)
        {
            answered = true;
            host.Send(Encode(Welcome{{1}, {{0, "Mallory", true}}, {}, State::Lobby}));
        }
    }
    const Pointer ben = joining.get();
    std::mt19937 random(2);
    for (int i = 0; i < 3000; ++i)
    {
        host.SendNonsense(random);
        host.Update();
        ben->Update();
        for (const Session::Received& message : ben->TakeReceived())
        {
            EXPECT_NE(message.sender, ben->LocalId());
        }
    }
    EXPECT_FALSE(ben->Ended());
    EXPECT_LE(ben->Players().size(), 256u);
}
