#pragma once

#include <GalaxyEggbert/Math/Vector.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace GalaxyEggbert::Math
{
    // Red, green, blue and alpha of eight bits each, in this order in memory: an array of them is
    // the pixels of an RGBA8 texture. The alpha is straight (not multiplied into the colour) unless
    // a function says otherwise.
    struct Color
    {
        std::uint8_t r = 0;
        std::uint8_t g = 0;
        std::uint8_t b = 0;
        std::uint8_t a = 0;

        constexpr Color() = default;
        // Channels outside 0-255 are clamped.
        constexpr Color(int red, int green, int blue, int alpha = 255)
            : r(ClampChannel(red)), g(ClampChannel(green)), b(ClampChannel(blue)), a(ClampChannel(alpha))
        {
        }

        // Channels of 0 to 1 need FromUnit: as whole numbers they would all be black.
        Color(float red, float green, float blue, float alpha = 1.0f) = delete;

        // From channels of 0 to 1.
        [[nodiscard]] static Color FromUnit(float red, float green, float blue, float alpha = 1.0f)
        {
            return {UnitToChannel(red), UnitToChannel(green), UnitToChannel(blue), UnitToChannel(alpha)};
        }
        [[nodiscard]] static Color FromUnit(const Vec4& c) { return FromUnit(c.x, c.y, c.z, c.w); }

        [[nodiscard]] constexpr Vec3 ToVec3() const
        {
            return {static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f, static_cast<float>(b) / 255.0f};
        }
        [[nodiscard]] constexpr Vec4 ToVec4() const { return {ToVec3(), static_cast<float>(a) / 255.0f}; }

        friend constexpr bool operator==(const Color&, const Color&) = default;

    private:
        [[nodiscard]] static constexpr std::uint8_t ClampChannel(int value)
        {
            return static_cast<std::uint8_t>(std::clamp(value, 0, 255));
        }

        // To the nearest channel value, a tie to the even one; not a number gives 0.
        [[nodiscard]] static int UnitToChannel(float value)
        {
            const float scaled = value * 255.0f;
            if (std::isnan(scaled) || scaled <= 0.0f)
            {
                return 0;
            }
            if (scaled >= 255.0f)
            {
                return 255;
            }
            const float rounded = std::floor(scaled + 0.5f);
            const int whole = static_cast<int>(rounded);
            return rounded - scaled == 0.5f && whole % 2 != 0 ? whole - 1 : whole;
        }
    };
    static_assert(sizeof(Color) == 4);

    // Every channel, the alpha too, times the factor (0 when it is negative).
    [[nodiscard]] constexpr Color operator*(const Color& color, float factor)
    {
        const float scaled = factor * 65536.0f;
        const std::uint32_t fixed = !(scaled > 0.0f)       ? 0U
                                    : scaled >= 16777215.0f ? 16777215U
                                                            : static_cast<std::uint32_t>(scaled);
        const auto channel = [fixed](std::uint8_t value) {
            return static_cast<int>(std::min(std::uint32_t{255}, (std::uint32_t{value} * fixed) >> 16));
        };
        return {channel(color.r), channel(color.g), channel(color.b), channel(color.a)};
    }

    namespace Colors
    {
        inline constexpr Color White{255, 255, 255, 255};
        inline constexpr Color Black{0, 0, 0, 255};
        inline constexpr Color Transparent{0, 0, 0, 0};
        inline constexpr Color NavajoWhite{255, 222, 173, 255};
    }
}
