#include <GalaxyEggbert/Math/Frustum.hpp>

namespace GalaxyEggbert::Math
{
    Frustum::Frustum(const Mat4& viewProjection)
    {
        const auto& m = viewProjection.m;
        // A visible point has -w <= x <= w, -w <= y <= w and 0 <= z <= w after the projection; each
        // plane is one of those limits, written out with the matrix's columns.
        const auto plane = [&](float w, int column, float sign) {
            const auto part = [&](int row) { return w * m[row][3] + sign * m[row][column]; };
            return Plane{Vec3(part(0), part(1), part(2)), part(3)};
        };
        planes_ = {plane(0.0f, 2, -1.0f),  plane(-1.0f, 2, 1.0f), plane(-1.0f, 0, -1.0f),
                   plane(-1.0f, 0, 1.0f), plane(-1.0f, 1, 1.0f), plane(-1.0f, 1, -1.0f)};
        for (Plane& p : planes_)
        {
            const float length = Length(p.normal);
            p.normal *= 1.0f / length;
            p.distance /= length;
        }
    }

    bool Frustum::MayShow(const Vec3& centre, float radius) const
    {
        for (const Plane& p : planes_)
        {
            const double distance = static_cast<double>(p.normal.x) * centre.x +
                                    static_cast<double>(p.normal.y) * centre.y +
                                    static_cast<double>(p.normal.z) * centre.z + p.distance;
            if (distance > radius)
            {
                return false;
            }
        }
        return true;
    }
}
