// The packets of the local network game, byte for byte as the released versions send them. The bytes
// here were written by the original encoder (CNA 011460b7, 2026-12-30), not by the code under test:
// when one of these fails, this version no longer plays with the released ones.

#include <GalaxyEggbert/Net/LanProtocol.hpp>

#include <gtest/gtest.h>

#include <random>

using namespace GalaxyEggbert::Net::Lan;

namespace
{
    const Bytes kAnnounce{0x02, 0x01, 0x07, 0xef, 0x02, 0, 0, 0, 0x04, 0, 0, 0, 0, 0, 0, 0, 0x02, 0, 0, 0,
                          0x03, 0x41, 0x6e, 0x6e, 0x03, 0, 0, 0,
                          0, 0, 0, 0, 0x05, 0, 0, 0, 0x01, 0, 0, 0, 0x78, 0x56, 0x34, 0x12, 0x02, 0, 0, 0, 0xcd, 0, 0, 0,
                          0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11};
    const Bytes kHello{0x01, 0x01, 0x03, 0x42, 0x65, 0x6e};
    const Bytes kWelcome{0x02, 0x01, 0x02, 0x02, 0x00, 0x03, 0x41, 0x6e, 0x6e, 0x01, 0x01, 0x03, 0x42, 0x65, 0x6e, 0x00,
                         0x08, 0x01, 0x05, 0, 0, 0, 0x00, 0x01, 0xff, 0xff, 0xff, 0xff, 0, 0, 0, 0, 0};
    const Bytes kWelcomePlaying = [] {
        Bytes bytes = kWelcome;
        bytes.insert(bytes.end(), {0x53, 0x01});
        return bytes;
    }();
    const Bytes kJoined{0x03, 0x01, 0x03, 0x03, 0x44, 0x61, 0x6e, 0x00};
    const Bytes kLeft{0x04, 0x02, 0x01, 0x03};
    const Bytes kGameData{0x10, 0x01, 0x00, 0x03, 0x01, 0x02, 0xff};
    const Bytes kLooseGameData{0x10, 0x01, 0x00, 0x00, 0x01, 0x02, 0xff};

    Welcome SomeWelcome()
    {
        Welcome welcome;
        welcome.yourIds = {2};
        welcome.players = {{0, "Ann", true}, {1, "Ben", false}};
        welcome.properties[0] = 5;
        welcome.properties[2] = -1;
        return welcome;
    }

    // No part of a packet is read past its end, whatever stands in it.
    template<typename Decoder>
    void ExpectCutOnesRefused(const Bytes& whole, Decoder decode, std::size_t optionalEnd = 0)
    {
        for (std::size_t size = 0; size + optionalEnd < whole.size(); ++size)
        {
            EXPECT_FALSE(decode(std::span(whole).first(size))) << size << " bytes of " << whole.size();
        }
    }
}

TEST(LanProtocol, Search)
{
    EXPECT_EQ(EncodeSearch(), (Bytes{0x01, 0x01, 0x01}));
    EXPECT_TRUE(IsSearch(Bytes{0x01, 0x01, 0x01}));
    EXPECT_FALSE(IsSearch(Bytes{0x01, 0x01}));
    EXPECT_FALSE(IsSearch(Bytes{0x01, 0x01, 0x02})); // another kind of game
    EXPECT_FALSE(IsSearch(kAnnounce));
}

TEST(LanProtocol, Announce)
{
    Announce announce;
    announce.port = 61191;
    announce.players = 2;
    announce.mostPlayers = 4;
    announce.freePlaces = 2;
    announce.host = "Ann";
    announce.properties[kVersionSlot] = 5;
    announce.properties[kContentSlot] = 0x12345678;
    announce.properties[kWorldSlot] = 205;
    announce.instance = 0x1122334455667788ULL;
    EXPECT_EQ(Encode(announce), kAnnounce);

    const auto read = DecodeAnnounce(kAnnounce);
    ASSERT_TRUE(read);
    EXPECT_EQ(read->port, 61191);
    EXPECT_EQ(read->players, 2);
    EXPECT_EQ(read->mostPlayers, 4);
    EXPECT_EQ(read->freePlaces, 2);
    EXPECT_EQ(read->host, "Ann");
    EXPECT_EQ(read->properties, announce.properties);
    EXPECT_EQ(read->instance, announce.instance);
}

TEST(LanProtocol, AnnounceOfTheOldestHosts)
{
    const auto read = DecodeAnnounce(std::span(kAnnounce).first(kAnnounce.size() - 8));
    ASSERT_TRUE(read);
    EXPECT_EQ(read->instance, 0u);
    ExpectCutOnesRefused(kAnnounce, DecodeAnnounce, 8);
}

TEST(LanProtocol, AnnounceWithBadProperties)
{
    Bytes twice = kAnnounce;
    twice[36] = 0; // the second one's slot is the first's again
    EXPECT_FALSE(DecodeAnnounce(twice));
    Bytes outside = kAnnounce;
    outside[36] = 8;
    EXPECT_FALSE(DecodeAnnounce(outside));
    Bytes tooMany = kAnnounce;
    tooMany[24] = 9;
    EXPECT_FALSE(DecodeAnnounce(tooMany));
}

TEST(LanProtocol, HelloAndLongText)
{
    EXPECT_EQ(Encode(Hello{{"Ben"}}), kHello);
    const auto read = DecodeHello(kHello);
    ASSERT_TRUE(read);
    EXPECT_EQ(read->names, std::vector<std::string>{"Ben"});
    ExpectCutOnesRefused(kHello, DecodeHello);

    const std::string longName(130, 'x'); // its length takes two bytes
    const Bytes bytes = Encode(Hello{{longName}});
    EXPECT_EQ(Bytes(bytes.begin(), bytes.begin() + 6), (Bytes{0x01, 0x01, 0x82, 0x01, 0x78, 0x78}));
    ASSERT_TRUE(DecodeHello(bytes));
    EXPECT_EQ(DecodeHello(bytes)->names.front(), longName);
}

TEST(LanProtocol, Welcome)
{
    Welcome welcome = SomeWelcome();
    EXPECT_EQ(Encode(welcome), kWelcome);
    welcome.state = State::Playing;
    EXPECT_EQ(Encode(welcome), kWelcomePlaying);

    const auto read = DecodeWelcome(kWelcomePlaying);
    ASSERT_TRUE(read);
    EXPECT_EQ(read->yourIds, welcome.yourIds);
    ASSERT_EQ(read->players.size(), 2u);
    EXPECT_EQ(read->players[0].name, "Ann");
    EXPECT_TRUE(read->players[0].host);
    EXPECT_EQ(read->players[1].id, 1);
    EXPECT_FALSE(read->players[1].host);
    EXPECT_EQ(read->properties, welcome.properties);
    EXPECT_EQ(read->state, State::Playing);
    ExpectCutOnesRefused(kWelcome, DecodeWelcome);
}

TEST(LanProtocol, JoinedAndLeft)
{
    EXPECT_EQ(Encode(Joined{{{3, "Dan", false}}}), kJoined);
    const auto joined = DecodeJoined(kJoined);
    ASSERT_TRUE(joined);
    ASSERT_EQ(joined->players.size(), 1u);
    EXPECT_EQ(joined->players[0].id, 3);
    EXPECT_EQ(joined->players[0].name, "Dan");
    ExpectCutOnesRefused(kJoined, DecodeJoined);

    EXPECT_EQ(Encode(Left{{1, 3}}), kLeft);
    const auto left = DecodeLeft(kLeft);
    ASSERT_TRUE(left);
    EXPECT_EQ(left->ids, (std::vector<std::uint8_t>{1, 3}));
    ExpectCutOnesRefused(kLeft, DecodeLeft);
}

TEST(LanProtocol, StateAndSettings)
{
    EXPECT_EQ(Encode(State::Playing), (Bytes{0x06, 0x01}));
    EXPECT_EQ(Encode(Settings{4, 0, true, false}), (Bytes{0x09, 0x04, 0x00, 0x01, 0x00}));
}

TEST(LanProtocol, GameData)
{
    EXPECT_EQ(Encode(GameData{1, 0, true, {1, 2, 255}}), kGameData);
    EXPECT_EQ(Encode(GameData{1, 0, false, {1, 2, 255}}), kLooseGameData);
    const auto read = DecodeGameData(kGameData);
    ASSERT_TRUE(read);
    EXPECT_EQ(read->sender, 1);
    EXPECT_EQ(read->receiver, 0);
    EXPECT_TRUE(read->reliable);
    EXPECT_EQ(read->bytes, (Bytes{1, 2, 255}));
    EXPECT_FALSE(DecodeGameData(kLooseGameData)->reliable);
    ExpectCutOnesRefused(kGameData, DecodeGameData, 3); // of any length, also none
    EXPECT_FALSE(DecodeGameData(kHello));

    Bytes unknownFlag = kGameData;
    unknownFlag[3] = 0x83;
    EXPECT_FALSE(DecodeGameData(unknownFlag));
}

// Whatever comes from the network is refused or read, never more. Under the sanitizers
// (docs/handbook/03-build-and-run.md) this shows any step outside a packet.
TEST(LanProtocol, DamagedPackets)
{
    std::mt19937 random(1);
    for (const Bytes& packet : {kAnnounce, kHello, kWelcomePlaying, kJoined, kLeft, kGameData})
    {
        for (int i = 0; i < 20000; ++i)
        {
            Bytes damaged = packet;
            for (int changes = 1 + static_cast<int>(random() % 3); changes > 0; --changes)
            {
                damaged[random() % damaged.size()] = static_cast<std::uint8_t>(random());
            }
            damaged.resize(random() % (damaged.size() + 1));
            (void)IsSearch(damaged);
            (void)DecodeAnnounce(damaged);
            (void)DecodeHello(damaged);
            (void)DecodeWelcome(damaged);
            (void)DecodeJoined(damaged);
            (void)DecodeLeft(damaged);
            (void)DecodeGameData(damaged);
        }
    }
}

TEST(LanProtocol, Addresses)
{
    const auto expect = [](const char* text, const char* host, int port) {
        const auto address = ParseAddress(text, 61190);
        ASSERT_TRUE(address) << text;
        EXPECT_EQ(address->host, host);
        EXPECT_EQ(address->port, port);
    };
    expect("192.168.1.20", "192.168.1.20", 61190);
    expect("my-pc.example:7000", "my-pc.example", 7000);
    expect("a:65535", "a", 65535);
    for (const char* bad : {"", ":", ":80", "a:", "a:0", "a:65536", "a:+1", "a:1x", "a:000080", "a b", "a:1:2", "::1", " a"})
    {
        EXPECT_FALSE(ParseAddress(bad, 61190)) << '"' << bad << '"';
    }
}
