#include <GalaxyEggbert/Net/LanProtocol.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>

namespace GalaxyEggbert::Net::Lan
{
    namespace
    {
        // The first bytes of the packets on kSearchPort.
        constexpr std::uint8_t kSearchTag = 0x01;
        constexpr std::uint8_t kAnnounceTag = 0x02;
        constexpr std::uint8_t kSearchVersion = 1;
        constexpr std::uint8_t kLocalNetworkGame = 1; // the kind of game looked for

        // Blocks that may stand at the end of a packet.
        constexpr std::uint8_t kGuestsBlock = 0x47; // one byte a player, 1 a guest: this game has none
        constexpr std::uint8_t kStateBlock = 0x53;  // Welcome's state, when it is not the lobby

        // How GameData travels, as the packet itself says it.
        constexpr std::uint8_t kReliableFlag = 1;
        constexpr std::uint8_t kInOrderFlag = 2;
        constexpr std::uint8_t kKnownFlags = 7;

        class Writer
        {
        public:
            explicit Writer(std::uint8_t tag) { bytes.push_back(tag); }

            void U8(std::uint8_t value) { bytes.push_back(value); }
            void Bool(bool value) { U8(value ? 1 : 0); }
            void U16(std::uint16_t value) { Little(value, 2); }
            void I32(std::int32_t value) { Little(static_cast<std::uint32_t>(value), 4); }
            void U64(std::uint64_t value) { Little(value, 8); }
            void Text(const std::string& text)
            {
                std::size_t length = text.size();
                while (length >= 0x80)
                {
                    U8(static_cast<std::uint8_t>(length | 0x80));
                    length >>= 7;
                }
                U8(static_cast<std::uint8_t>(length));
                bytes.insert(bytes.end(), text.begin(), text.end());
            }
            // How many follow. No list here ever comes near 255.
            void Count(std::size_t count) { U8(static_cast<std::uint8_t>(count)); }

            Bytes bytes;

        private:
            void Little(std::uint64_t value, int size)
            {
                for (int i = 0; i < size; ++i)
                {
                    bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
                }
            }
        };

        // Reads past the end give zeros and make Failed() true: a packet is read to its end first and
        // then looked at once.
        class Reader
        {
        public:
            explicit Reader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

            std::uint8_t U8() { return static_cast<std::uint8_t>(Little(1)); }
            bool Bool() { return U8() != 0; }
            std::uint16_t U16() { return static_cast<std::uint16_t>(Little(2)); }
            std::int32_t I32() { return static_cast<std::int32_t>(Little(4)); }
            std::uint64_t U64() { return Little(8); }
            std::string Text()
            {
                std::size_t length = 0;
                for (int shift = 0;; shift += 7)
                {
                    const std::uint8_t part = U8();
                    length |= static_cast<std::size_t>(part & 0x7F) << shift;
                    if ((part & 0x80) == 0)
                    {
                        break;
                    }
                    if (shift == 14) // longer than any packet
                    {
                        failed_ = true;
                        return {};
                    }
                }
                const auto text = Take(length);
                return {text.begin(), text.end()};
            }
            Bytes Rest()
            {
                const auto rest = Take(Left());
                return {rest.begin(), rest.end()};
            }
            [[nodiscard]] std::size_t Left() const { return bytes_.size(); }
            [[nodiscard]] std::uint8_t Next() const { return bytes_.empty() ? 0 : bytes_.front(); }
            [[nodiscard]] bool Failed() const { return failed_; }

        private:
            std::span<const std::uint8_t> Take(std::size_t count)
            {
                if (count > bytes_.size())
                {
                    failed_ = true;
                    bytes_ = {};
                    return {};
                }
                const auto taken = bytes_.first(count);
                bytes_ = bytes_.subspan(count);
                return taken;
            }
            std::uint64_t Little(std::size_t size)
            {
                std::uint64_t value = 0;
                int shift = 0;
                for (const std::uint8_t byte : Take(size))
                {
                    value |= static_cast<std::uint64_t>(byte) << shift;
                    shift += 8;
                }
                return value;
            }

            std::span<const std::uint8_t> bytes_;
            bool failed_ = false;
        };

        // A reader behind the packet's first byte, when that is @p tag.
        std::optional<Reader> Open(std::span<const std::uint8_t> bytes, std::uint8_t tag)
        {
            if (bytes.empty() || bytes.front() != tag)
            {
                return std::nullopt;
            }
            return Reader(bytes.subspan(1));
        }
        std::optional<Reader> Open(std::span<const std::uint8_t> bytes, Tag tag)
        {
            return Open(bytes, static_cast<std::uint8_t>(tag));
        }

        void WritePlayers(Writer& writer, const std::vector<Player>& players)
        {
            writer.Count(players.size());
            for (const Player& player : players)
            {
                writer.U8(player.id);
                writer.Text(player.name);
                writer.Bool(player.host);
            }
        }

        std::vector<Player> ReadPlayers(Reader& reader)
        {
            std::vector<Player> players;
            for (int left = reader.U8(); left > 0 && !reader.Failed(); --left)
            {
                Player player;
                player.id = reader.U8();
                player.name = reader.Text();
                player.host = reader.Bool();
                players.push_back(std::move(player));
            }
            return players;
        }

        // Which of the @p players are guests, when the packet says so: read over.
        void SkipGuests(Reader& reader, std::size_t players)
        {
            if (reader.Left() >= 2 && reader.Next() == kGuestsBlock)
            {
                reader.U8();
                const std::size_t count = reader.U8();
                for (std::size_t i = 0; i < std::max(count, players); ++i)
                {
                    reader.U8();
                }
            }
        }
    }

    // --- Looking for games ------------------------------------------------------------------------
    Bytes EncodeSearch()
    {
        return {kSearchTag, kSearchVersion, kLocalNetworkGame};
    }

    bool IsSearch(std::span<const std::uint8_t> bytes)
    {
        const Bytes search = EncodeSearch();
        return bytes.size() >= search.size() && std::ranges::equal(bytes.first(search.size()), search);
    }

    Bytes Encode(const Announce& announce)
    {
        Writer writer(kAnnounceTag);
        writer.U8(kSearchVersion);
        writer.U16(announce.port);
        writer.I32(announce.players);
        writer.I32(announce.mostPlayers);
        writer.I32(announce.reservedPlaces);
        writer.I32(announce.freePlaces);
        writer.Text(announce.host);
        const auto there = [](const auto& property) { return property.has_value(); };
        writer.I32(static_cast<std::int32_t>(std::ranges::count_if(announce.properties, there)));
        for (std::size_t slot = 0; slot < announce.properties.size(); ++slot)
        {
            if (announce.properties[slot])
            {
                writer.I32(static_cast<std::int32_t>(slot));
                writer.I32(*announce.properties[slot]);
            }
        }
        writer.U64(announce.instance);
        return std::move(writer.bytes);
    }

    std::optional<Announce> DecodeAnnounce(std::span<const std::uint8_t> bytes)
    {
        auto reader = Open(bytes, kAnnounceTag);
        if (!reader || reader->U8() != kSearchVersion)
        {
            return std::nullopt;
        }
        Announce announce;
        announce.port = reader->U16();
        announce.players = reader->I32();
        announce.mostPlayers = reader->I32();
        announce.reservedPlaces = reader->I32();
        announce.freePlaces = reader->I32();
        announce.host = reader->Text();
        const std::int32_t count = reader->I32();
        if (count < 0 || count > static_cast<std::int32_t>(announce.properties.size()))
        {
            return std::nullopt;
        }
        for (std::int32_t i = 0; i < count; ++i)
        {
            const std::int32_t slot = reader->I32();
            const std::int32_t value = reader->I32();
            if (slot < 0 || slot >= static_cast<std::int32_t>(announce.properties.size()) ||
                announce.properties[static_cast<std::size_t>(slot)])
            {
                return std::nullopt;
            }
            announce.properties[static_cast<std::size_t>(slot)] = value;
        }
        if (reader->Left() >= 8) // the oldest hosts do not say it
        {
            announce.instance = reader->U64();
        }
        if (reader->Failed())
        {
            return std::nullopt;
        }
        return announce;
    }

    // --- In a game --------------------------------------------------------------------------------
    Bytes Encode(const Hello& hello)
    {
        Writer writer(static_cast<std::uint8_t>(Tag::Hello));
        writer.Count(hello.names.size());
        for (const std::string& name : hello.names)
        {
            writer.Text(name);
        }
        return std::move(writer.bytes);
    }

    std::optional<Hello> DecodeHello(std::span<const std::uint8_t> bytes)
    {
        auto reader = Open(bytes, Tag::Hello);
        if (!reader)
        {
            return std::nullopt;
        }
        Hello hello;
        for (int left = reader->U8(); left > 0 && !reader->Failed(); --left)
        {
            hello.names.push_back(reader->Text());
        }
        if (reader->Failed())
        {
            return std::nullopt;
        }
        return hello;
    }

    Bytes Encode(const Welcome& welcome)
    {
        Writer writer(static_cast<std::uint8_t>(Tag::Welcome));
        writer.Count(welcome.yourIds.size());
        for (const std::uint8_t id : welcome.yourIds)
        {
            writer.U8(id);
        }
        WritePlayers(writer, welcome.players);
        writer.Count(welcome.properties.size());
        for (const auto& property : welcome.properties)
        {
            writer.Bool(property.has_value());
            if (property)
            {
                writer.I32(*property);
            }
        }
        if (welcome.state != State::Lobby)
        {
            writer.U8(kStateBlock);
            writer.U8(static_cast<std::uint8_t>(welcome.state));
        }
        return std::move(writer.bytes);
    }

    std::optional<Welcome> DecodeWelcome(std::span<const std::uint8_t> bytes)
    {
        auto reader = Open(bytes, Tag::Welcome);
        if (!reader)
        {
            return std::nullopt;
        }
        Welcome welcome;
        for (int left = reader->U8(); left > 0 && !reader->Failed(); --left)
        {
            welcome.yourIds.push_back(reader->U8());
        }
        welcome.players = ReadPlayers(*reader);
        const std::size_t count = reader->U8();
        if (count > welcome.properties.size())
        {
            return std::nullopt;
        }
        for (std::size_t slot = 0; slot < count; ++slot)
        {
            if (reader->Bool())
            {
                welcome.properties[slot] = reader->I32();
            }
        }
        SkipGuests(*reader, welcome.players.size());
        if (reader->Left() > 0 && reader->U8() == kStateBlock)
        {
            welcome.state = reader->Bool() ? State::Playing : State::Lobby;
        }
        if (reader->Failed())
        {
            return std::nullopt;
        }
        return welcome;
    }

    Bytes Encode(const Joined& joined)
    {
        Writer writer(static_cast<std::uint8_t>(Tag::Joined));
        WritePlayers(writer, joined.players);
        return std::move(writer.bytes);
    }

    std::optional<Joined> DecodeJoined(std::span<const std::uint8_t> bytes)
    {
        auto reader = Open(bytes, Tag::Joined);
        if (!reader)
        {
            return std::nullopt;
        }
        Joined joined{ReadPlayers(*reader)};
        if (reader->Failed())
        {
            return std::nullopt;
        }
        return joined;
    }

    Bytes Encode(const Left& left)
    {
        Writer writer(static_cast<std::uint8_t>(Tag::Left));
        writer.Count(left.ids.size());
        for (const std::uint8_t id : left.ids)
        {
            writer.U8(id);
        }
        return std::move(writer.bytes);
    }

    std::optional<Left> DecodeLeft(std::span<const std::uint8_t> bytes)
    {
        auto reader = Open(bytes, Tag::Left);
        if (!reader)
        {
            return std::nullopt;
        }
        Left left;
        for (int count = reader->U8(); count > 0 && !reader->Failed(); --count)
        {
            left.ids.push_back(reader->U8());
        }
        if (reader->Failed())
        {
            return std::nullopt;
        }
        return left;
    }

    Bytes Encode(State state)
    {
        return {static_cast<std::uint8_t>(Tag::State), static_cast<std::uint8_t>(state)};
    }

    Bytes Encode(const Settings& settings)
    {
        Writer writer(static_cast<std::uint8_t>(Tag::Settings));
        writer.U8(settings.mostPlayers);
        writer.U8(settings.reservedPlaces);
        writer.Bool(settings.joinWhilePlaying);
        writer.Bool(settings.hostMayChange);
        return std::move(writer.bytes);
    }

    Bytes Encode(const GameData& data)
    {
        Writer writer(static_cast<std::uint8_t>(Tag::GameData));
        writer.U8(data.sender);
        writer.U8(data.receiver);
        writer.U8(data.reliable ? kReliableFlag | kInOrderFlag : 0);
        writer.bytes.insert(writer.bytes.end(), data.bytes.begin(), data.bytes.end());
        return std::move(writer.bytes);
    }

    std::optional<GameData> DecodeGameData(std::span<const std::uint8_t> bytes)
    {
        auto reader = Open(bytes, Tag::GameData);
        if (!reader)
        {
            return std::nullopt;
        }
        GameData data;
        data.sender = reader->U8();
        data.receiver = reader->U8();
        const std::uint8_t flags = reader->U8();
        data.reliable = (flags & kReliableFlag) != 0;
        data.bytes = reader->Rest();
        if (reader->Failed() || (flags & ~kKnownFlags) != 0)
        {
            return std::nullopt;
        }
        return data;
    }

    // --- Addresses --------------------------------------------------------------------------------
    std::optional<Address> ParseAddress(std::string_view text, std::uint16_t usualPort)
    {
        const auto isBlank = [](char c) { return c == '\0' || std::isspace(static_cast<unsigned char>(c)) != 0; };
        const std::size_t colon = text.find(':');
        const std::string_view host = text.substr(0, colon);
        if (host.empty() || std::ranges::any_of(text, isBlank))
        {
            return std::nullopt;
        }
        if (colon == std::string_view::npos)
        {
            return Address{std::string(host), usualPort};
        }
        const std::string_view digits = text.substr(colon + 1);
        std::uint16_t port = 0;
        const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), port);
        if (error != std::errc{} || end != digits.data() + digits.size() || port == 0 || digits.size() > 5)
        {
            return std::nullopt;
        }
        return Address{std::string(host), port};
    }
}
