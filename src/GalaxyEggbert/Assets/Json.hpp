#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace GalaxyEggbert::Assets
{
    // A value read from JSON text (RFC 8259): the models' descriptions, a server's answers.
    class Json
    {
    public:
        using Array = std::vector<Json>;
        using Object = std::vector<std::pair<std::string, Json>>; // in the file's order

        // Throws std::runtime_error saying what is wrong and at which line.
        [[nodiscard]] static Json Parse(std::string_view text);

        // Each throws std::runtime_error when the value is of another kind.
        [[nodiscard]] const std::string& String() const;
        [[nodiscard]] double Number() const;
        [[nodiscard]] bool Bool() const;
        [[nodiscard]] const Array& Items() const;

        [[nodiscard]] bool IsNull() const noexcept { return std::holds_alternative<std::nullptr_t>(value_); }

        // An object's member; nullptr when it has none of this name, or when it is null.
        [[nodiscard]] const Json* Find(std::string_view name) const;
        // The same as text, empty when there is none.
        [[nodiscard]] std::string StringOr(std::string_view name, std::string_view otherwise) const;

    private:
        friend class JsonParser;
        std::variant<std::nullptr_t, bool, double, std::string, Array, Object> value_ = nullptr;
    };
}
