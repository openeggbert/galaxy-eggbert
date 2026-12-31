// What is said to a server for games on the internet and what it answers. The answers here are those of
// cna-gamer-services-server (commit be2f92a, 2026-12-31), shortened where that changes nothing; the relay's
// packets are its protocol/golden/relay-v1.json.

#include <GalaxyEggbert/Net/ServerProtocol.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <utility>

using namespace GalaxyEggbert::Net;
using namespace GalaxyEggbert::Net::Server;

namespace
{
    const std::string kAnn = "864e09c653fd16764ee4ec0d4d64b6a8";
    const std::string kBen = "d409169477fb3904b8b49b23ba834288";
    const std::string kGame = "acdded654cdadcdfd556d4bc79a31d09";
    const std::string kToken(64, 'a');

    const std::string kAsBenSeesIt =
        R"({"allowJoinInProgress":true,"currentGamers":2,"hostGamertag":"Ann","hostId":"11b5c8262f11eb4aa1ed04edcc5b75f6",)"
        R"("hostMachine":"864e09c653fd16764ee4ec0d4d64b6a8","kind":"player","machine":"d409169477fb3904b8b49b23ba834288",)"
        R"("maxGamers":4,"members":[{"gamertag":"Ann","machine":"864e09c653fd16764ee4ec0d4d64b6a8","ordinal":0,)"
        R"("privateSlot":false,"userId":"11b5c8262f11eb4aa1ed04edcc5b75f6"},{"gamertag":"Ben",)"
        R"("machine":"d409169477fb3904b8b49b23ba834288","ordinal":1,"privateSlot":false,)"
        R"("userId":"b83290c251de3b8217fc433784cea196"}],"openPrivateSlots":0,"openPublicSlots":2,"privateSlots":0,)"
        R"("properties":[4,5,201,null,null,null,null,null],"revision":2,"session":"acdded654cdadcdfd556d4bc79a31d09",)"
        R"("state":"lobby"})";

    std::string Answer(const std::string& result, const std::string& code = "OK")
    {
        return R"({"error":")" + code + R"(","id":"id-1","result":)" + result + R"(,"v":1})";
    }

    std::string Replaced(std::string text, const std::string& what, const std::string& with)
    {
        const std::size_t at = text.find(what);
        EXPECT_NE(at, std::string::npos) << what;
        return text.replace(at, what.size(), with);
    }

    // The code of the Error that @p work throws; empty: none.
    template <class Work>
    std::string CodeOf(Work work)
    {
        try
        {
            (void)work();
            return {};
        }
        catch (const Error& error)
        {
            return std::string(error.Code());
        }
    }

    Lan::Bytes FromHex(const std::string& digits)
    {
        Lan::Bytes bytes;
        for (std::size_t i = 0; i < digits.size(); i += 2)
        {
            bytes.push_back(static_cast<std::uint8_t>(std::stoi(digits.substr(i, 2), nullptr, 16)));
        }
        return bytes;
    }
}

// --- Where a server is ----------------------------------------------------------------------------
TEST(ServerAddress, HasTheRelayBesideTheControl)
{
    const auto address = ParseAddress("https://games.example.org:47831/cna/v1");
    ASSERT_TRUE(address);
    EXPECT_EQ(address->control, "https://games.example.org:47831/cna/v1");
    EXPECT_EQ(address->relay, "wss://games.example.org:47831/cna/relay/v1");
    EXPECT_TRUE(address->encrypted);
}

TEST(ServerAddress, UnencryptedOnlyOnThisMachine)
{
    EXPECT_TRUE(ParseAddress("http://127.0.0.1:47931/cna/v1"));
    EXPECT_TRUE(ParseAddress("http://[::1]:47931/cna/v1"));
    EXPECT_FALSE(ParseAddress("http://192.168.1.20:47831/cna/v1"));
    EXPECT_FALSE(ParseAddress("http://127.0.0.1.example.org/cna/v1"));
    EXPECT_FALSE(ParseAddress("http://localhost:47931/cna/v1")); // a name may lead anywhere
}

TEST(ServerAddress, NothingElseIsOne)
{
    for (const char* text : {"", "https://", "https:///cna/v1", "games.example.org", "ftp://games.example.org/cna/v1",
                             "https://games.example.org/", "https://a@b/cna/v1", "https://a b/cna/v1", "https://a/x/cna/v1",
                             "https://a?/cna/v1", "https://a#/cna/v1"})
    {
        EXPECT_FALSE(ParseAddress(text)) << text;
    }
}

// --- Asking ---------------------------------------------------------------------------------------
TEST(ServerRequest, IsWhatTheServerReads)
{
    EXPECT_EQ(EncodeRequest("id-1", "sessions.get", GameArguments(kGame), kToken),
              R"({"v":1,"id":"id-1","game":"galaxy-eggbert","op":"sessions.get","args":{"session":")" + kGame +
                  R"("},"token":")" + kToken + R"("})");
    EXPECT_EQ(EncodeRequest("id-1", "auth.refresh", RefreshArguments("x"), ""),
              R"({"v":1,"id":"id-1","game":"galaxy-eggbert","op":"auth.refresh","args":{"refreshToken":"x"}})");
}

TEST(ServerRequest, APasswordMayHaveAnyCharacter)
{
    EXPECT_EQ(LoginArguments("ann", "\"\\/\n\x01\xC5\xBE"), "{\"username\":\"ann\",\"password\":\"\\\"\\\\/\\u000a\\u0001\xC5\xBE\"}");
}

TEST(ServerRequest, MakesFindsAndChangesAGame)
{
    const Lan::Properties properties{4, -5, 201};
    EXPECT_EQ(CreateArguments(properties, 4, kToken),
              R"({"kind":"player","maxGamers":4,"privateSlots":0,"properties":[4,-5,201,null,null,null,null,null],)"
              R"("allowJoinInProgress":true,"participants":[")" + kToken + R"("]})");
    EXPECT_EQ(FindArguments(properties, 32),
              R"({"kind":"player","localCount":1,"properties":[4,-5,201,null,null,null,null,null],"start":0,"limit":32})");
    const Game game = DecodeOwnGame(DecodeAnswer(Answer(kAsBenSeesIt), "id-1"));
    EXPECT_EQ(StateArguments(game, Lan::State::Playing),
              R"({"session":")" + kGame + R"(","revision":2,"maxGamers":4,"privateSlots":0,)"
              R"("properties":[4,5,201,null,null,null,null,null],"state":"playing","allowJoinInProgress":true})");
}

TEST(ServerRequest, HasANumberOfItsOwn)
{
    const std::string one = NewRequestId();
    EXPECT_NE(one, NewRequestId());
    EXPECT_LE(one.size(), 64u);
    EXPECT_EQ(one.find_first_not_of("0123456789abcdef-"), std::string::npos);
}

// --- Its answers ----------------------------------------------------------------------------------
TEST(ServerAnswer, ARefusalIsAnErrorWithTheServersWord)
{
    EXPECT_EQ(CodeOf([] { return DecodeAnswer(Answer("{}", "SESSION_FULL"), "id-1"); }), "SESSION_FULL");
    EXPECT_FALSE(Error("SESSION_FULL").Passing());
    EXPECT_TRUE(Error("RATE_LIMITED").Passing());
    EXPECT_TRUE(Error(kConnectionLost).Passing());
}

TEST(ServerAnswer, WhatIsNotOneIsRefused)
{
    for (const std::string& text : {std::string(), std::string("<html>"), std::string("[]"), std::string("{}"),
                                    Replaced(Answer("{}"), "id-1", "id-2"), Replaced(Answer("{}"), "\"v\":1", "\"v\":2"),
                                    Replaced(Answer("{}"), "\"OK\"", "7"), Replaced(Answer("{}"), "\"result\"", "\"other\"")})
    {
        EXPECT_EQ(CodeOf([&] { return DecodeAnswer(text, "id-1"); }), kBadAnswer) << text;
    }
}

TEST(ServerAnswer, SignsIn)
{
    const std::string answer = Answer(
        R"({"expires":1798714993,"identity":{"allowOnlineSessions":true,"displayName":"Ann","gamertag":"Ann",)"
        R"("userId":"eda7b16db7ffc055bcebaf7ebcb7279b"},"refreshExpires":1801303393,"refreshToken":")" + std::string(64, 'b') +
        R"(","serverTime":1798711393,"token":")" + kToken + R"("})");
    const SignIn signIn = DecodeSignIn(DecodeAnswer(answer, "id-1"));
    EXPECT_EQ(signIn.name, "Ann");
    EXPECT_EQ(signIn.userId, "eda7b16db7ffc055bcebaf7ebcb7279b");
    EXPECT_EQ(signIn.token, kToken);
    EXPECT_EQ(signIn.refreshToken, std::string(64, 'b'));
    EXPECT_EQ(signIn.seconds, 3600);
    // The latest time an answer may name (the year 9999): the clock must not run over.
    const SignIn endless = DecodeSignIn(DecodeAnswer(Replaced(answer, "\"expires\":1798714993", "\"expires\":253402300799"), "id-1"));
    EXPECT_EQ(endless.seconds, 3600);
    EXPECT_EQ(CodeOf([&] { return DecodeSignIn(DecodeAnswer(Replaced(answer, "aaaa", "\\r\\nX"), "id-1")); }), kBadAnswer);
}

TEST(ServerAnswer, TellsAGameAndWhoIsInIt)
{
    const Game game = DecodeOwnGame(DecodeAnswer(Answer(kAsBenSeesIt), "id-1"));
    EXPECT_EQ(game.id, kGame);
    EXPECT_EQ(game.host, "Ann");
    EXPECT_EQ(game.state, Lan::State::Lobby);
    EXPECT_EQ(game.players, 2);
    EXPECT_EQ(game.mostPlayers, 4);
    EXPECT_EQ(game.freePlaces, 2);
    EXPECT_EQ(game.revision, 2);
    EXPECT_EQ(game.properties, (Lan::Properties{4, 5, 201}));
    EXPECT_EQ(game.machine, kBen);
    EXPECT_EQ(game.hostMachine, kAnn);
    EXPECT_FALSE(game.Hosted());
    ASSERT_EQ(game.members.size(), 2u);
    EXPECT_EQ(game.MemberAt(kAnn)->player, 1); // the released versions count them from 1
    EXPECT_EQ(game.MemberAt(kBen)->player, 2);
    EXPECT_EQ(game.MemberAt(kBen)->name, "Ben");
    EXPECT_EQ(game.MemberAt("none"), nullptr);
}

TEST(ServerAnswer, AGameThatCannotBeIsRefused)
{
    for (const auto& [what, with] : std::vector<std::pair<std::string, std::string>>{
             {"\"lobby\"", "\"ended\""},
             {"\"maxGamers\":4", "\"maxGamers\":400"},
             {"\"maxGamers\":4", "\"maxGamers\":3.5"},
             {"\"currentGamers\":2", "\"currentGamers\":5"},
             {"[4,5,201,null,null,null,null,null]", "[4,5,201]"},
             {"[4,5,201,", "[4,5,99999999999,"},
             {"[4,5,201,", "[4,5,\"201\","},
             {"\"ordinal\":1", "\"ordinal\":0"},
             {"\"ordinal\":1", "\"ordinal\":31"},
             {"\"ordinal\":1", "\"ordinal\":-1"},
             {"\"session\":\"acdd", "\"session\":\"../."},
             {"\"machine\":\"d409169477fb3904b8b49b23ba834288\",\"maxGamers\"",
              "\"machine\":\"00000000000000000000000000000001\",\"maxGamers\""},
             {"\"revision\":2", "\"revision\":0"}})
    {
        const std::string answer = Answer(Replaced(kAsBenSeesIt, what, with));
        EXPECT_EQ(CodeOf([&] { return DecodeOwnGame(DecodeAnswer(answer, "id-1")); }), kBadAnswer) << with;
    }
}

TEST(ServerAnswer, ListsGames)
{
    // A list does not say who is in them, nor which machine asks.
    std::string listed = Replaced(kAsBenSeesIt, "\"machine\":\"d409169477fb3904b8b49b23ba834288\",", "");
    const std::size_t members = listed.find("\"members\":");
    listed.erase(members, listed.find("],", members) + 2 - members);
    const auto games = DecodeGames(DecodeAnswer(Answer("{\"sessions\":[" + listed + "," + listed + "],\"total\":2}"), "id-1"));
    ASSERT_EQ(games.size(), 2u);
    EXPECT_EQ(games[1].host, "Ann");
    EXPECT_EQ(games[1].freePlaces, 2);
    EXPECT_TRUE(DecodeGames(DecodeAnswer(Answer("{\"sessions\":[]}"), "id-1")).empty());
    EXPECT_EQ(CodeOf([] { return DecodeGames(DecodeAnswer(Answer("{}"), "id-1")); }), kBadAnswer);
}

// --- The relay ------------------------------------------------------------------------------------
TEST(ServerRelay, LetsInByATicket)
{
    const std::string result = R"({"expires":1798711461,"machine":")" + kBen + R"(","maxDatagramBytes":4096,"relayVersion":1,)" +
                               R"("serverTime":1798711401,"session":")" + kGame + R"(","ticket":")" + kToken + R"("})";
    const RelayTicket ticket = DecodeRelayTicket(DecodeAnswer(Answer(result), "id-1"));
    EXPECT_EQ(ticket.ticket, kToken);
    EXPECT_EQ(ticket.machine, kBen);
    EXPECT_EQ(EncodeRelayHello(ticket),
              R"({"v":1,"id":"relay-connect","game":"galaxy-eggbert","ticket":")" + kToken + R"("})");

    const std::string welcome = Replaced(Answer(result), "id-1", "relay-connect");
    EXPECT_TRUE(IsRelayWelcome(welcome, ticket));
    EXPECT_FALSE(IsRelayWelcome(Replaced(welcome, "\"OK\"", "\"NOT_AUTHORIZED\""), ticket));
    EXPECT_FALSE(IsRelayWelcome(Replaced(welcome, kBen, kAnn), ticket));
    EXPECT_FALSE(IsRelayWelcome(Replaced(welcome, "4096", "1200"), ticket)); // less than ENet may send
    EXPECT_FALSE(IsRelayWelcome("", ticket));
}

TEST(ServerRelay, FramesAreTheServersOwn)
{
    const std::string whole = "434e52010100000000112233445566778899aabbccddeeff000102ff";
    const Lan::Bytes bytes = FromHex(whole);
    const auto frame = DecodeRelayFrame(bytes);
    ASSERT_TRUE(frame);
    EXPECT_EQ(frame->machine, "00112233445566778899aabbccddeeff");
    EXPECT_TRUE(std::ranges::equal(frame->datagram, FromHex("000102ff")));
    EXPECT_EQ(Encode(*frame), bytes);

    for (const char* bad : {"", "43", "434e5201010000", "434e52010100000000112233445566778899aabbccddee",
                            "004e52010100000000112233445566778899aabbccddeeff000102ff",
                            "434e52020100000000112233445566778899aabbccddeeff000102ff",
                            "434e52010200000000112233445566778899aabbccddeeff000102ff",
                            "434e52010101000000112233445566778899aabbccddeeff000102ff",
                            "434e52010100010000112233445566778899aabbccddeeff000102ff",
                            "434e52010100000100112233445566778899aabbccddeeff000102ff",
                            "434e52010100000000112233445566778899aabbccddeeff",
                            "434e52010100000000000000000000000000000000000000000102ff"})
    {
        EXPECT_FALSE(DecodeRelayFrame(FromHex(bad))) << bad;
    }
    Lan::Bytes large(kRelayHeader + kLargestDatagram + 1);
    std::ranges::copy(bytes, large.begin());
    EXPECT_FALSE(DecodeRelayFrame(large));
    large.pop_back();
    EXPECT_TRUE(DecodeRelayFrame(large));
}
