#include <GalaxyEggbert/Assets/Json.hpp>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <stdexcept>

namespace GalaxyEggbert::Assets
{
    // Reads one value after another from the front of the text.
    class JsonParser
    {
    public:
        explicit JsonParser(std::string_view text) : text_(text) {}

        Json ParseDocument()
        {
            Json value = ParseValue(0);
            SkipSpace();
            if (at_ != text_.size())
            {
                Fail("text after the end");
            }
            return value;
        }

    private:
        static constexpr int kDeepest = 64;

        [[noreturn]] void Fail(const std::string& what) const
        {
            const auto read = text_.substr(0, std::min(at_, text_.size()));
            throw std::runtime_error("JSON, line " + std::to_string(1 + std::ranges::count(read, '\n')) + ": " + what);
        }

        void SkipSpace()
        {
            while (at_ < text_.size() && std::string_view(" \t\r\n").contains(text_[at_]))
            {
                ++at_;
            }
        }

        // The next character that means something, without taking it; 0 at the end.
        char Peek()
        {
            SkipSpace();
            return at_ < text_.size() ? text_[at_] : '\0';
        }

        bool Take(std::string_view word)
        {
            SkipSpace();
            if (!text_.substr(at_).starts_with(word))
            {
                return false;
            }
            at_ += word.size();
            return true;
        }

        void Expect(std::string_view word)
        {
            if (!Take(word))
            {
                Fail("'" + std::string(word) + "' expected");
            }
        }

        Json ParseValue(int depth)
        {
            if (depth > kDeepest)
            {
                Fail("nested too deep");
            }
            Json value;
            switch (Peek())
            {
                case '{': value.value_ = ParseObject(depth); break;
                case '[': value.value_ = ParseArray(depth); break;
                case '"': value.value_ = ParseString(); break;
                case 't': Expect("true"); value.value_ = true; break;
                case 'f': Expect("false"); value.value_ = false; break;
                case 'n': Expect("null"); break;
                default: value.value_ = ParseNumber(); break;
            }
            return value;
        }

        Json::Object ParseObject(int depth)
        {
            Json::Object object;
            Expect("{");
            if (Take("}"))
            {
                return object;
            }
            do
            {
                SkipSpace();
                std::string name = ParseString();
                Expect(":");
                object.emplace_back(std::move(name), ParseValue(depth + 1));
            } while (Take(","));
            Expect("}");
            return object;
        }

        Json::Array ParseArray(int depth)
        {
            Json::Array array;
            Expect("[");
            if (Take("]"))
            {
                return array;
            }
            do
            {
                array.push_back(ParseValue(depth + 1));
            } while (Take(","));
            Expect("]");
            return array;
        }

        double ParseNumber()
        {
            double number = 0.0;
            const char* first = text_.data() + at_;
            const char* last = text_.data() + text_.size();
            // from_chars would also take "nan", "inf" and "01", which JSON does not have.
            const char* digits = first != last && *first == '-' ? first + 1 : first;
            const auto isDigit = [last](const char* at) { return at != last && *at >= '0' && *at <= '9'; };
            const bool wellFormed = isDigit(digits) && !(*digits == '0' && isDigit(digits + 1));
            const auto [end, error] = std::from_chars(first, last, number);
            if (!wellFormed || error != std::errc{})
            {
                Fail("a value expected");
            }
            at_ += static_cast<std::size_t>(end - first);
            return number;
        }

        std::string ParseString()
        {
            Expect("\"");
            std::string string;
            while (true)
            {
                if (at_ >= text_.size())
                {
                    Fail("a string without its end");
                }
                const char c = text_[at_++];
                if (c == '"')
                {
                    return string;
                }
                if (c == '\\')
                {
                    ParseEscape(string);
                }
                else if (static_cast<unsigned char>(c) < 0x20)
                {
                    Fail("a control character in a string");
                }
                else
                {
                    string += c;
                }
            }
        }

        void ParseEscape(std::string& string)
        {
            const char c = at_ < text_.size() ? text_[at_++] : '\0';
            switch (c)
            {
                case '"':
                case '\\':
                case '/': string += c; break;
                case 'b': string += '\b'; break;
                case 'f': string += '\f'; break;
                case 'n': string += '\n'; break;
                case 'r': string += '\r'; break;
                case 't': string += '\t'; break;
                case 'u': AppendUtf8(string, ParseCodePoint()); break;
                default: Fail("an unknown escape in a string");
            }
        }

        std::uint32_t ParseHex4()
        {
            std::uint32_t unit = 0;
            const char* first = text_.data() + at_;
            if (text_.size() - at_ < 4 || std::from_chars(first, first + 4, unit, 16).ptr != first + 4)
            {
                Fail("four hexadecimal digits expected");
            }
            at_ += 4;
            return unit;
        }

        // Characters beyond 0xFFFF are written as two \u escapes (UTF-16's pairs).
        std::uint32_t ParseCodePoint()
        {
            const std::uint32_t high = ParseHex4();
            if (high < 0xD800 || high > 0xDFFF)
            {
                return high;
            }
            if (high <= 0xDBFF && text_.substr(at_).starts_with("\\u"))
            {
                at_ += 2;
                const std::uint32_t low = ParseHex4();
                if (low >= 0xDC00 && low <= 0xDFFF)
                {
                    return 0x10000 + ((high - 0xD800) << 10) + (low - 0xDC00);
                }
            }
            Fail("half a character in a string");
        }

        static void AppendUtf8(std::string& string, std::uint32_t code)
        {
            const auto add = [&](std::uint32_t byte) { string += static_cast<char>(byte); };
            if (code < 0x80)
            {
                add(code);
            }
            else if (code < 0x800)
            {
                add(0xC0 | (code >> 6));
                add(0x80 | (code & 0x3F));
            }
            else if (code < 0x10000)
            {
                add(0xE0 | (code >> 12));
                add(0x80 | ((code >> 6) & 0x3F));
                add(0x80 | (code & 0x3F));
            }
            else
            {
                add(0xF0 | (code >> 18));
                add(0x80 | ((code >> 12) & 0x3F));
                add(0x80 | ((code >> 6) & 0x3F));
                add(0x80 | (code & 0x3F));
            }
        }

        std::string_view text_;
        std::size_t at_ = 0;
    };

    namespace
    {
        template <class T, class Variant>
        const T& Get(const Variant& value, const char* kind)
        {
            if (const T* found = std::get_if<T>(&value))
            {
                return *found;
            }
            throw std::runtime_error(std::string("JSON: ") + kind + " expected");
        }
    }

    Json Json::Parse(std::string_view text)
    {
        return JsonParser(text).ParseDocument();
    }

    const std::string& Json::String() const
    {
        return Get<std::string>(value_, "a string");
    }

    double Json::Number() const
    {
        return Get<double>(value_, "a number");
    }

    bool Json::Bool() const
    {
        return Get<bool>(value_, "true or false");
    }

    const Json::Array& Json::Items() const
    {
        return Get<Array>(value_, "an array");
    }

    const Json* Json::Find(std::string_view name) const
    {
        for (const auto& [memberName, value] : Get<Object>(value_, "an object"))
        {
            if (memberName == name)
            {
                return std::holds_alternative<std::nullptr_t>(value.value_) ? nullptr : &value;
            }
        }
        return nullptr;
    }

    std::string Json::StringOr(std::string_view name, std::string_view otherwise) const
    {
        const Json* value = Find(name);
        return value != nullptr ? value->String() : std::string(otherwise);
    }
}
