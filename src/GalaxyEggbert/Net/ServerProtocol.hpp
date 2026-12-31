#pragma once

#include <GalaxyEggbert/Assets/Json.hpp>
#include <GalaxyEggbert/Net/LanProtocol.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// What the game and a server for games on the internet say to each other. The server is
// cna-gamer-services-server; its folder protocol/ describes all of this (v1.md, relay-v1.md), and
// docs/handbook/10-server.md says how to run one. No connections here: ServerConnection.hpp has them.
//
// Everything but the games themselves is asked over HTTPS: JSON there, JSON back. What the players of a
// game send each other goes through the server's relay, over a WebSocket: ENet's datagrams, each with the
// machine it is for or comes from in front.
//
// The released versions up to 0.5.0 speak the same, and play together with this one.
namespace GalaxyEggbert::Net::Server
{
    // --- Where a server is ------------------------------------------------------------------------
    struct Address
    {
        std::string control; // https://host:port/cna/v1
        std::string relay;   // wss://host:port/cna/relay/v1
        bool encrypted = true;
    };
    // "https://host:port/cna/v1". Without encryption, "http://", only on this machine itself (127.0.0.1 or
    // [::1]), for tests. nullopt when it is anything else.
    [[nodiscard]] std::optional<Address> ParseAddress(std::string_view endpoint);

    // --- What went wrong --------------------------------------------------------------------------
    // The server's own word for it, such as "SESSION_FULL", or one of these of ours.
    inline constexpr std::string_view kNoConnection = "NO_CONNECTION";     // it cannot be reached
    inline constexpr std::string_view kConnectionLost = "CONNECTION_LOST"; // it was reached; no answer came
    inline constexpr std::string_view kNotTrusted = "NOT_TRUSTED";         // its certificate is not valid
    inline constexpr std::string_view kBadAnswer = "BAD_ANSWER";           // not one of this protocol

    class Error : public std::runtime_error
    {
    public:
        explicit Error(std::string_view code) : std::runtime_error(std::string(code)) {}
        [[nodiscard]] std::string_view Code() const noexcept { return what(); }
        // Whether the same may work a moment later.
        [[nodiscard]] bool Passing() const noexcept;
    };

    // --- Asking -----------------------------------------------------------------------------------
    // Another one every time, unlike those of any other program too.
    [[nodiscard]] std::string NewRequestId();
    // @p arguments is a JSON object; @p token who asks, empty for signing in.
    [[nodiscard]] std::string EncodeRequest(std::string_view id, std::string_view operation, std::string_view arguments,
                                            std::string_view token);
    // The answer's result. Throws Error with the server's code when it refused.
    [[nodiscard]] Assets::Json DecodeAnswer(std::string_view text, std::string_view id);

    // --- Signing in -------------------------------------------------------------------------------
    struct SignIn
    {
        std::string userId;
        std::string name;         // what the others see
        std::string token;        // goes with every request; for an hour
        std::string refreshToken; // for a new token, once; lasts 30 days
        std::int64_t seconds = 0; // how long the token is good for
    };
    [[nodiscard]] std::string LoginArguments(std::string_view account, std::string_view password);
    [[nodiscard]] std::string RefreshArguments(std::string_view refreshToken);
    [[nodiscard]] SignIn DecodeSignIn(const Assets::Json& result);

    // --- Games ------------------------------------------------------------------------------------
    // A machine in a game: 32 hexadecimal digits, given by the server.
    struct Member
    {
        std::string userId;
        std::string name;
        std::string machine;
        std::uint8_t player = 0; // his number in the game
    };
    struct Game
    {
        std::string id;
        std::string host; // the name
        Lan::State state = Lan::State::Lobby;
        int players = 0;
        int mostPlayers = 0;
        int freePlaces = 0;
        Lan::Properties properties;
        int revision = 0; // one more with every change
        std::string hostMachine;
        // Only of a game this machine is in:
        std::string machine; // this one
        std::vector<Member> members;

        [[nodiscard]] bool Hosted() const { return machine == hostMachine; }
        [[nodiscard]] const Member* MemberAt(std::string_view machineId) const;
    };
    [[nodiscard]] std::string CreateArguments(const Lan::Properties& properties, int mostPlayers, std::string_view token);
    [[nodiscard]] std::string FindArguments(const Lan::Properties& wanted, int most);
    [[nodiscard]] std::string GameArguments(std::string_view game);                            // get, touch, leave
    [[nodiscard]] std::string EnterArguments(std::string_view game, std::string_view token);   // join, relayTicket
    [[nodiscard]] std::string StateArguments(const Game& game, Lan::State state);
    [[nodiscard]] std::vector<Game> DecodeGames(const Assets::Json& result);
    [[nodiscard]] Game DecodeOwnGame(const Assets::Json& result);

    // --- The relay --------------------------------------------------------------------------------
    // Lets this machine into the relay once, within a minute.
    struct RelayTicket
    {
        std::string ticket;
        std::string game;
        std::string machine;
    };
    [[nodiscard]] RelayTicket DecodeRelayTicket(const Assets::Json& result);
    // The first message to the relay, and whether its answer lets us in.
    [[nodiscard]] std::string EncodeRelayHello(const RelayTicket& ticket);
    [[nodiscard]] bool IsRelayWelcome(std::string_view answer, const RelayTicket& ticket);

    inline constexpr std::size_t kLargestDatagram = 4096;
    inline constexpr std::size_t kRelayHeader = 24;

    struct RelayFrame
    {
        std::string machine; // whom it is for, or whose it is
        std::span<const std::uint8_t> datagram;
    };
    [[nodiscard]] Lan::Bytes Encode(const RelayFrame& frame);
    [[nodiscard]] std::optional<RelayFrame> DecodeRelayFrame(std::span<const std::uint8_t> bytes);
}
