#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The packets that let games on a local network find each other and keep together who is in a game.
// What the players do goes inside them, as GameData; those bytes are NetProtocol.hpp's.
//
// The layout is the one Galaxy Eggbert has always used (up to 2026 through CNA's networking), byte
// for byte, so that this version plays with the released ones: numbers little-endian, a text its
// length in bytes (seven bits a byte, the lowest first) and then its UTF-8. The first byte says
// which packet it is. Do not change what is here: put new things into NetProtocol.hpp, which has a
// version number.
//
// A packet that is not exactly one of these is refused by the Decode functions (std::nullopt).
namespace GalaxyEggbert::Net::Lan
{
    using Bytes = std::vector<std::uint8_t>;

    // Eight numbers a host tells about its game, each of them there or not. Which is which:
    // kVersionSlot and the others.
    using Properties = std::array<std::optional<std::int32_t>, 8>;
    inline constexpr std::size_t kVersionSlot = 0; // NetProtocol's version
    inline constexpr std::size_t kContentSlot = 1; // a hash of the multiplayer worlds
    inline constexpr std::size_t kWorldSlot = 2;   // the world the host has chosen

    // --- Looking for games, on kSearchPort --------------------------------------------------------
    inline constexpr std::uint16_t kSearchPort = 61190;

    // A host's answer to a search.
    struct Announce
    {
        std::uint16_t port = 0; // where its game is
        std::int32_t players = 0;
        std::int32_t mostPlayers = 0;
        std::int32_t reservedPlaces = 0; // never used by the game: 0
        std::int32_t freePlaces = 0;
        std::string host;
        Properties properties;
        std::uint64_t instance = 0; // another one every game: the same host met by two ways is one game
    };

    [[nodiscard]] Bytes EncodeSearch();
    [[nodiscard]] bool IsSearch(std::span<const std::uint8_t> bytes);
    [[nodiscard]] Bytes Encode(const Announce& announce);
    [[nodiscard]] std::optional<Announce> DecodeAnnounce(std::span<const std::uint8_t> bytes);

    // --- In a game --------------------------------------------------------------------------------
    enum class Tag : std::uint8_t
    {
        Hello = 0x01,    // one who has just connected, to the host: who he is
        Welcome = 0x02,  // the host's answer: his number and everyone already there
        Joined = 0x03,   // the host, to the others: who came
        Left = 0x04,     // the host: who went
        State = 0x06,    // the host: in the lobby or playing
        Settings = 0x09, // the host: the game's settings
        GameData = 0x10, // what the players tell each other
        // Released versions send some more that say nothing this game needs (0x05-0x0E: another host,
        // the properties again, who is ready, which players share a machine, times); left unread.
    };

    struct Player
    {
        std::uint8_t id = 0;
        std::string name;
        bool host = false;
    };

    enum class State : std::uint8_t
    {
        Lobby = 0,
        Playing = 1,
    };

    struct Hello
    {
        std::vector<std::string> names; // this game sends one
    };
    struct Welcome
    {
        std::vector<std::uint8_t> yourIds; // for Hello's names, in their order
        std::vector<Player> players;       // those there before
        Properties properties;
        State state = State::Lobby;
    };
    struct Joined
    {
        std::vector<Player> players;
    };
    struct Left
    {
        std::vector<std::uint8_t> ids;
    };
    struct Settings
    {
        std::uint8_t mostPlayers = 0;
        std::uint8_t reservedPlaces = 0;
        bool joinWhilePlaying = false;
        bool hostMayChange = false; // another takes over when the host leaves: not in this game
    };
    struct GameData
    {
        std::uint8_t sender = 0;
        std::uint8_t receiver = 0;
        bool reliable = true;
        Bytes bytes;
    };

    [[nodiscard]] Bytes Encode(const Hello& hello);
    [[nodiscard]] Bytes Encode(const Welcome& welcome);
    [[nodiscard]] Bytes Encode(const Joined& joined);
    [[nodiscard]] Bytes Encode(const Left& left);
    [[nodiscard]] Bytes Encode(State state);
    [[nodiscard]] Bytes Encode(const Settings& settings);
    [[nodiscard]] Bytes Encode(const GameData& data);

    [[nodiscard]] std::optional<Hello> DecodeHello(std::span<const std::uint8_t> bytes);
    [[nodiscard]] std::optional<Welcome> DecodeWelcome(std::span<const std::uint8_t> bytes);
    [[nodiscard]] std::optional<Joined> DecodeJoined(std::span<const std::uint8_t> bytes);
    [[nodiscard]] std::optional<Left> DecodeLeft(std::span<const std::uint8_t> bytes);
    [[nodiscard]] std::optional<GameData> DecodeGameData(std::span<const std::uint8_t> bytes);

    // --- Addresses --------------------------------------------------------------------------------
    struct Address
    {
        std::string host; // a name or an IPv4 address
        std::uint16_t port = 0;
    };
    // "host" or "host:port" as a player types it; nullopt when it is neither.
    [[nodiscard]] std::optional<Address> ParseAddress(std::string_view text, std::uint16_t usualPort);
}
