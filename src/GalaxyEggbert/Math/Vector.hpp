#pragma once

#include <cmath>

// The game's vectors. Plain values: public members, no hidden state.
//
// The products below are summed in double and rounded to float once. The golden traces, the saved
// demos and the golden frames were recorded with exactly this arithmetic, so a "simpler" float
// expression here would move them.
namespace GalaxyEggbert::Math
{
    struct Vec2
    {
        float x = 0.0f;
        float y = 0.0f;

        friend constexpr bool operator==(const Vec2&, const Vec2&) = default;
    };

    struct Vec3
    {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;

        constexpr Vec3() = default;
        constexpr Vec3(float px, float py, float pz) : x(px), y(py), z(pz) {}
        explicit constexpr Vec3(float all) : x(all), y(all), z(all) {}

        constexpr Vec3& operator+=(const Vec3& other)
        {
            x += other.x;
            y += other.y;
            z += other.z;
            return *this;
        }
        constexpr Vec3& operator-=(const Vec3& other)
        {
            x -= other.x;
            y -= other.y;
            z -= other.z;
            return *this;
        }
        constexpr Vec3& operator*=(float scale)
        {
            x *= scale;
            y *= scale;
            z *= scale;
            return *this;
        }

        friend constexpr bool operator==(const Vec3&, const Vec3&) = default;
    };

    struct Vec4
    {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        float w = 0.0f;

        constexpr Vec4() = default;
        constexpr Vec4(float px, float py, float pz, float pw) : x(px), y(py), z(pz), w(pw) {}
        constexpr Vec4(const Vec3& xyz, float pw) : x(xyz.x), y(xyz.y), z(xyz.z), w(pw) {}

        friend constexpr bool operator==(const Vec4&, const Vec4&) = default;
    };

    [[nodiscard]] constexpr Vec2 operator+(const Vec2& a, const Vec2& b) { return {a.x + b.x, a.y + b.y}; }
    [[nodiscard]] constexpr Vec2 operator-(const Vec2& a, const Vec2& b) { return {a.x - b.x, a.y - b.y}; }
    [[nodiscard]] constexpr Vec2 operator*(const Vec2& v, float scale) { return {v.x * scale, v.y * scale}; }

    [[nodiscard]] constexpr Vec3 operator+(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    [[nodiscard]] constexpr Vec3 operator-(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    [[nodiscard]] constexpr Vec3 operator-(const Vec3& v) { return {-v.x, -v.y, -v.z}; }
    [[nodiscard]] constexpr Vec3 operator*(const Vec3& a, const Vec3& b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
    [[nodiscard]] constexpr Vec3 operator*(const Vec3& v, float scale) { return {v.x * scale, v.y * scale, v.z * scale}; }
    [[nodiscard]] constexpr Vec3 operator*(float scale, const Vec3& v) { return v * scale; }
    // By the reciprocal, not three divisions: the recorded frames were made so.
    [[nodiscard]] constexpr Vec3 operator/(const Vec3& v, float divider) { return v * (1.0f / divider); }

    [[nodiscard]] constexpr Vec4 operator+(const Vec4& a, const Vec4& b)
    {
        return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w};
    }
    [[nodiscard]] constexpr Vec4 operator-(const Vec4& a, const Vec4& b)
    {
        return {a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w};
    }
    [[nodiscard]] constexpr Vec4 operator*(const Vec4& v, float scale)
    {
        return {v.x * scale, v.y * scale, v.z * scale, v.w * scale};
    }
    [[nodiscard]] constexpr Vec4 operator/(const Vec4& v, float divider) { return v * (1.0f / divider); }

    [[nodiscard]] constexpr float Dot(const Vec3& a, const Vec3& b)
    {
        return static_cast<float>(static_cast<double>(a.x) * b.x + static_cast<double>(a.y) * b.y +
                                  static_cast<double>(a.z) * b.z);
    }

    [[nodiscard]] constexpr Vec3 Cross(const Vec3& a, const Vec3& b)
    {
        return {static_cast<float>(static_cast<double>(a.y) * b.z - static_cast<double>(a.z) * b.y),
                static_cast<float>(static_cast<double>(a.z) * b.x - static_cast<double>(a.x) * b.z),
                static_cast<float>(static_cast<double>(a.x) * b.y - static_cast<double>(a.y) * b.x)};
    }

    [[nodiscard]] constexpr float LengthSquared(const Vec3& v) { return Dot(v, v); }

    [[nodiscard]] inline float Length(const Vec3& v)
    {
        return static_cast<float>(std::sqrt(static_cast<double>(v.x) * v.x + static_cast<double>(v.y) * v.y +
                                            static_cast<double>(v.z) * v.z));
    }

    [[nodiscard]] inline float Distance(const Vec3& a, const Vec3& b)
    {
        const double x = static_cast<double>(a.x) - b.x;
        const double y = static_cast<double>(a.y) - b.y;
        const double z = static_cast<double>(a.z) - b.z;
        return static_cast<float>(std::sqrt(x * x + y * y + z * z));
    }

    // A zero vector has no direction: its result is not a number. Callers that can meet one check first.
    [[nodiscard]] inline Vec3 Normalize(const Vec3& v)
    {
        const double inverse = 1.0 / static_cast<double>(Length(v));
        return {static_cast<float>(static_cast<double>(v.x) * inverse),
                static_cast<float>(static_cast<double>(v.y) * inverse),
                static_cast<float>(static_cast<double>(v.z) * inverse)};
    }

    [[nodiscard]] constexpr float Lerp(float a, float b, float amount)
    {
        return static_cast<float>(static_cast<double>(a) +
                                  (static_cast<double>(b) - static_cast<double>(a)) * static_cast<double>(amount));
    }

    [[nodiscard]] constexpr Vec3 Lerp(const Vec3& a, const Vec3& b, float amount)
    {
        return {Lerp(a.x, b.x, amount), Lerp(a.y, b.y, amount), Lerp(a.z, b.z, amount)};
    }
}
