#pragma once

// A rotation as the models' animation clips store it.
namespace GalaxyEggbert::Math
{
    struct Quat
    {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        float w = 1.0f;

        friend constexpr bool operator==(const Quat&, const Quat&) = default;
    };

    // The shortest way round from a (amount 0) to b (amount 1).
    [[nodiscard]] Quat Slerp(const Quat& a, const Quat& b, float amount);
}
