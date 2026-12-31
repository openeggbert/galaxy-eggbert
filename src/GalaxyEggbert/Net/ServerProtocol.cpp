#include <GalaxyEggbert/Net/ServerProtocol.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <random>
#include <utility>

namespace GalaxyEggbert::Net::Server
{
    using Assets::Json;

    namespace
    {
        constexpr std::string_view kGame = "galaxy-eggbert"; // as the server's administrator has registered it
        constexpr std::string_view kControlPath = "/cna/v1";
        constexpr std::string_view kRelayPath = "/cna/relay/v1";
        constexpr std::string_view kRelayHelloId = "relay-connect";
        constexpr std::string_view kDigits = "0123456789abcdef";

        constexpr int kMostPlayers = 31;
        constexpr std::array<std::uint8_t, 8> kRelayStart{'C', 'N', 'R', 1, 1, 0, 0, 0}; // version, a datagram
        constexpr std::size_t kMachineBytes = 16;

        // --- Writing --------------------------------------------------------------------------------
        std::string Quoted(std::string_view text)
        {
            std::string quoted = "\"";
            for (const char c : text)
            {
                const auto byte = static_cast<unsigned char>(c);
                if (c == '"' || c == '\\')
                {
                    quoted += '\\';
                    quoted += c;
                }
                else if (byte < 0x20)
                {
                    quoted += "\\u00";
                    quoted += kDigits[byte >> 4];
                    quoted += kDigits[byte & 15];
                }
                else
                {
                    quoted += c;
                }
            }
            return quoted + '"';
        }

        class ObjectWriter
        {
        public:
            ObjectWriter& Json(std::string_view name, std::string_view value)
            {
                text_ += text_.empty() ? '{' : ',';
                text_ += Quoted(name);
                text_ += ':';
                text_ += value;
                return *this;
            }
            ObjectWriter& Text(std::string_view name, std::string_view value) { return Json(name, Quoted(value)); }
            ObjectWriter& Number(std::string_view name, int value) { return Json(name, std::to_string(value)); }
            ObjectWriter& Bool(std::string_view name, bool value) { return Json(name, value ? "true" : "false"); }

            [[nodiscard]] std::string Done() const { return text_.empty() ? "{}" : text_ + '}'; }

        private:
            std::string text_;
        };

        std::string PropertiesJson(const Lan::Properties& properties)
        {
            std::string json;
            for (const auto& property : properties)
            {
                json += json.empty() ? '[' : ',';
                json += property ? std::to_string(*property) : "null";
            }
            return json + ']';
        }

        // Everyone at this machine, by his token. One player at each.
        std::string Participants(std::string_view token) { return '[' + Quoted(token) + ']'; }

        std::string_view StateText(Lan::State state) { return state == Lan::State::Playing ? "playing" : "lobby"; }

        // --- Reading --------------------------------------------------------------------------------
        // Everything a server says is checked: whoever runs it, or stands between, is not us.
        [[noreturn]] void Refuse() { throw std::runtime_error("not an answer of this protocol"); }

        const Json& Need(const Json& object, std::string_view name)
        {
            const Json* value = object.Find(name);
            if (value == nullptr)
            {
                Refuse();
            }
            return *value;
        }

        std::string Text(const Json& object, std::string_view name, std::size_t longest)
        {
            const std::string& text = Need(object, name).String();
            if (text.empty() || text.size() > longest)
            {
                Refuse();
            }
            return text;
        }

        std::int64_t Number(const Json& value, std::int64_t least, std::int64_t most)
        {
            const double number = value.Number();
            if (number != std::floor(number) || number < static_cast<double>(least) || number > static_cast<double>(most))
            {
                Refuse();
            }
            return static_cast<std::int64_t>(number);
        }

        int Count(const Json& object, std::string_view name, int least, int most)
        {
            return static_cast<int>(Number(Need(object, name), least, most));
        }

        std::int64_t Time(const Json& object, std::string_view name) { return Number(Need(object, name), 0, 253402300799); }

        // @p length hexadecimal digits: a token, a machine, a game.
        std::string Hex(const Json& object, std::string_view name, std::size_t length)
        {
            std::string text = Text(object, name, length);
            if (text.size() != length || text.find_first_not_of(kDigits) != std::string::npos)
            {
                Refuse();
            }
            return text;
        }

        // Runs @p read; whatever it finds wrong is a bad answer.
        template <class Read>
        auto Checked(Read read)
        {
            try
            {
                return read();
            }
            catch (const std::runtime_error&)
            {
                throw Error(kBadAnswer);
            }
        }

        Lan::Properties ReadProperties(const Json& list)
        {
            Lan::Properties properties;
            if (list.Items().size() != properties.size())
            {
                Refuse();
            }
            for (std::size_t i = 0; i < properties.size(); ++i)
            {
                const Json& value = list.Items()[i];
                if (!value.IsNull())
                {
                    properties[i] = static_cast<std::int32_t>(Number(value, INT32_MIN, INT32_MAX));
                }
            }
            return properties;
        }

        Game ReadGame(const Json& object)
        {
            Game game;
            game.id = Hex(object, "session", 32);
            game.host = Text(object, "hostGamertag", 32);
            const std::string state = Text(object, "state", 16);
            if (state != StateText(Lan::State::Lobby) && state != StateText(Lan::State::Playing))
            {
                Refuse();
            }
            game.state = state == StateText(Lan::State::Playing) ? Lan::State::Playing : Lan::State::Lobby;
            game.mostPlayers = Count(object, "maxGamers", 2, kMostPlayers);
            game.players = Count(object, "currentGamers", 1, game.mostPlayers);
            game.freePlaces = Count(object, "openPublicSlots", 0, game.mostPlayers);
            game.properties = ReadProperties(Need(object, "properties"));
            game.revision = Count(object, "revision", 1, INT32_MAX);
            game.hostMachine = Hex(object, "hostMachine", 2 * kMachineBytes);
            return game;
        }

        Member ReadMember(const Json& object)
        {
            Member member;
            member.userId = Text(object, "userId", 64);
            member.name = Text(object, "gamertag", 32);
            member.machine = Hex(object, "machine", 2 * kMachineBytes);
            member.player = static_cast<std::uint8_t>(Count(object, "ordinal", 0, kMostPlayers - 1) + 1);
            return member;
        }

        // Whether @p host is only this machine itself, by its number.
        bool IsThisMachine(std::string_view host)
        {
            const std::string_view name = host.starts_with('[') ? host.substr(0, host.find(']') + 1) : host.substr(0, host.find(':'));
            return name == "127.0.0.1" || name == "[::1]";
        }
    }

    std::optional<Address> ParseAddress(std::string_view endpoint)
    {
        const auto take = [&endpoint](std::string_view start) {
            const bool there = endpoint.starts_with(start);
            endpoint.remove_prefix(there ? start.size() : 0);
            return there;
        };
        const bool encrypted = take("https://");
        if ((!encrypted && !take("http://")) || !endpoint.ends_with(kControlPath))
        {
            return std::nullopt;
        }
        const std::string host(endpoint.substr(0, endpoint.size() - kControlPath.size()));
        const auto allowed = [](char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || std::string_view(".-:[]").contains(c);
        };
        if (host.empty() || !std::ranges::all_of(host, allowed) || (!encrypted && !IsThisMachine(host)))
        {
            return std::nullopt;
        }
        const std::string s = encrypted ? "s" : "";
        return Address{"http" + s + "://" + host + std::string(kControlPath), "ws" + s + "://" + host + std::string(kRelayPath),
                       encrypted};
    }

    bool Error::Passing() const noexcept
    {
        constexpr std::array<std::string_view, 6> kPassing{kNoConnection, kConnectionLost, kNotTrusted,
                                                           kBadAnswer,    "RATE_LIMITED",  "INTERNAL_ERROR"};
        return std::ranges::contains(kPassing, Code());
    }

    // --- Asking -----------------------------------------------------------------------------------
    std::string NewRequestId()
    {
        static const std::string program = [] {
            std::random_device random;
            std::string digits;
            while (digits.size() < 32)
            {
                digits += kDigits[random() & 15];
            }
            return digits;
        }();
        static std::atomic<std::uint64_t> count{0};
        return program + '-' + std::to_string(++count);
    }

    std::string EncodeRequest(std::string_view id, std::string_view operation, std::string_view arguments, std::string_view token)
    {
        ObjectWriter request;
        request.Number("v", 1).Text("id", id).Text("game", kGame).Text("op", operation).Json("args", arguments);
        if (!token.empty())
        {
            request.Text("token", token);
        }
        return request.Done();
    }

    Json DecodeAnswer(std::string_view text, std::string_view id)
    {
        const Json answer = Checked([&] { return Json::Parse(text); });
        const std::string code = Checked([&] {
            if (Count(answer, "v", 1, 1) != 1 || Need(answer, "id").String() != id)
            {
                Refuse();
            }
            return Text(answer, "error", 64);
        });
        if (code != "OK")
        {
            throw Error(code);
        }
        return Checked([&] { return Need(answer, "result"); });
    }

    // --- Signing in -------------------------------------------------------------------------------
    std::string LoginArguments(std::string_view account, std::string_view password)
    {
        return ObjectWriter().Text("username", account).Text("password", password).Done();
    }

    std::string RefreshArguments(std::string_view refreshToken)
    {
        return ObjectWriter().Text("refreshToken", refreshToken).Done();
    }

    SignIn DecodeSignIn(const Json& result)
    {
        return Checked([&] {
            const Json& identity = Need(result, "identity");
            SignIn signIn;
            signIn.userId = Text(identity, "userId", 64);
            signIn.name = Text(identity, "gamertag", 32);
            signIn.token = Hex(result, "token", 64);
            signIn.refreshToken = Hex(result, "refreshToken", 64);
            constexpr std::int64_t kHour = 3600; // the server's tokens are never good for longer
            signIn.seconds = std::clamp<std::int64_t>(Time(result, "expires") - Time(result, "serverTime"), 0, kHour);
            return signIn;
        });
    }

    // --- Games ------------------------------------------------------------------------------------
    const Member* Game::MemberAt(std::string_view machineId) const
    {
        const auto member = std::ranges::find(members, machineId, &Member::machine);
        return member != members.end() ? &*member : nullptr;
    }

    std::string CreateArguments(const Lan::Properties& properties, int mostPlayers, std::string_view token)
    {
        return ObjectWriter()
            .Text("kind", "player")
            .Number("maxGamers", mostPlayers)
            .Number("privateSlots", 0)
            .Json("properties", PropertiesJson(properties))
            .Bool("allowJoinInProgress", true) // one whose connection dropped may come back into the match
            .Json("participants", Participants(token))
            .Done();
    }

    std::string FindArguments(const Lan::Properties& wanted, int most)
    {
        return ObjectWriter()
            .Text("kind", "player")
            .Number("localCount", 1)
            .Json("properties", PropertiesJson(wanted))
            .Number("start", 0)
            .Number("limit", most)
            .Done();
    }

    std::string GameArguments(std::string_view game) { return ObjectWriter().Text("session", game).Done(); }

    std::string EnterArguments(std::string_view game, std::string_view token)
    {
        return ObjectWriter().Text("session", game).Json("participants", Participants(token)).Done();
    }

    std::string StateArguments(const Game& game, Lan::State state)
    {
        return ObjectWriter()
            .Text("session", game.id)
            .Number("revision", game.revision)
            .Number("maxGamers", game.mostPlayers)
            .Number("privateSlots", 0)
            .Json("properties", PropertiesJson(game.properties))
            .Text("state", StateText(state))
            .Bool("allowJoinInProgress", true)
            .Done();
    }

    std::vector<Game> DecodeGames(const Json& result)
    {
        return Checked([&] {
            std::vector<Game> games;
            for (const Json& game : Need(result, "sessions").Items())
            {
                games.push_back(ReadGame(game));
            }
            return games;
        });
    }

    Game DecodeOwnGame(const Json& result)
    {
        return Checked([&] {
            Game game = ReadGame(result);
            game.machine = Hex(result, "machine", 2 * kMachineBytes);
            for (const Json& member : Need(result, "members").Items())
            {
                game.members.push_back(ReadMember(member));
                if (std::ranges::count(game.members, game.members.back().player, &Member::player) != 1)
                {
                    Refuse();
                }
            }
            if (game.MemberAt(game.machine) == nullptr || game.MemberAt(game.hostMachine) == nullptr)
            {
                Refuse();
            }
            return game;
        });
    }

    // --- The relay --------------------------------------------------------------------------------
    RelayTicket DecodeRelayTicket(const Json& result)
    {
        return Checked([&] {
            return RelayTicket{Hex(result, "ticket", 64), Hex(result, "session", 32), Hex(result, "machine", 2 * kMachineBytes)};
        });
    }

    std::string EncodeRelayHello(const RelayTicket& ticket)
    {
        return ObjectWriter().Number("v", 1).Text("id", kRelayHelloId).Text("game", kGame).Text("ticket", ticket.ticket).Done();
    }

    bool IsRelayWelcome(std::string_view answer, const RelayTicket& ticket)
    {
        try
        {
            const Json result = DecodeAnswer(answer, kRelayHelloId);
            return Checked([&] {
                return Hex(result, "session", 32) == ticket.game && Hex(result, "machine", 2 * kMachineBytes) == ticket.machine &&
                       Count(result, "maxDatagramBytes", 1, INT32_MAX) >= static_cast<int>(kLargestDatagram);
            });
        }
        catch (const Error&)
        {
            return false;
        }
    }

    Lan::Bytes Encode(const RelayFrame& frame)
    {
        Lan::Bytes bytes(kRelayStart.begin(), kRelayStart.end());
        const auto digit = [&frame](std::size_t i) {
            return static_cast<std::uint8_t>(kDigits.find(i < frame.machine.size() ? frame.machine[i] : '0') & 15);
        };
        for (std::size_t i = 0; i < kMachineBytes; ++i)
        {
            bytes.push_back(static_cast<std::uint8_t>(digit(2 * i) << 4 | digit(2 * i + 1)));
        }
        bytes.insert(bytes.end(), frame.datagram.begin(), frame.datagram.end());
        return bytes;
    }

    std::optional<RelayFrame> DecodeRelayFrame(std::span<const std::uint8_t> bytes)
    {
        if (bytes.size() <= kRelayHeader || bytes.size() > kRelayHeader + kLargestDatagram ||
            !std::ranges::equal(bytes.first(kRelayStart.size()), kRelayStart))
        {
            return std::nullopt;
        }
        RelayFrame frame;
        bool named = false; // a machine is never all zeros
        for (const std::uint8_t byte : bytes.subspan(kRelayStart.size(), kMachineBytes))
        {
            frame.machine += kDigits[byte >> 4];
            frame.machine += kDigits[byte & 15];
            named = named || byte != 0;
        }
        frame.datagram = bytes.subspan(kRelayHeader);
        return named ? std::optional(frame) : std::nullopt;
    }
}
