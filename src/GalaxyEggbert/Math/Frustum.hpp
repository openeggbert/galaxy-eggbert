#pragma once

#include <GalaxyEggbert/Math/Matrix.hpp>

#include <array>

namespace GalaxyEggbert::Math
{
    // The space a camera sees, for leaving out what it cannot.
    class Frustum
    {
    public:
        explicit Frustum(const Mat4& viewProjection);

        // False only when the sphere is wholly outside one of the planes. Near a corner it can say
        // true for a sphere just outside: that costs a draw, never a missing object.
        [[nodiscard]] bool MayShow(const Vec3& centre, float radius) const;

    private:
        // A point p is outside a plane when Dot(normal, p) + distance > 0.
        struct Plane
        {
            Vec3 normal;
            float distance = 0.0f;
        };
        std::array<Plane, 6> planes_;
    };
}
