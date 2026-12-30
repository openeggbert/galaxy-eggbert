#pragma once

#include "BoltPaths.hpp"
#include "TerrainLighting.hpp"

#include <GalaxyEggbert/Math/Vector.hpp>
#include <GalaxyEggbert/Render/MeshData.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace GalaxyEggbert::Game
{
    // The lightning in 3D (owner 2026-11-04, Q-002). The original has no scene for the bolt, only its
    // painted frames 305-307; here each frame is thin tubes along that frame's centre lines
    // (BoltPaths.hpp, traced from the sprites), as thick as the painted bolt, in its white core's
    // colour and evenly bright (the normals face the light: it glows rather than shades). A cell's
    // bolt is turned about the vertical by `yawRadians` so a column of them is not all in one plane;
    // its ends lie on the cell's axis, so the cells of a column join.
    inline constexpr int kBoltSides = 6;

    // Tubes of kBoltSides sides along polylines lying in a plane (z 0) -- the bolt's, the glue's
    // strands -- each point's ring as wide as its halfWidth, every vertex with `uv` and `normal`;
    // `place` maps the plane's points to the world. Wound as the builder's front faces
    // (cross(b - a, c - a) against the outward normal), so a tube is seen from outside.
    template <typename Place>
    inline void AppendPolylineTubes(Render::MeshBuilder& mesh, const BoltPoint* points,
                                    const BoltPolyline* polylines, BoltPolyline range,
                                    const Math::Vec2& uv,
                                    const Math::Vec3& normal, Place&& place)
    {
        using Math::Vec3;
        for (int line = range.first; line < range.first + range.count; ++line)
        {
            const auto& poly = polylines[line];
            for (int k = poly.first; k + 1 < poly.first + poly.count; ++k)
            {
                const auto& a = points[k];
                const auto& b = points[k + 1];
                const Vec3 pa(a.x, a.y, 0.0f), pb(b.x, b.y, 0.0f);
                Vec3 dir = pb - pa;
                if (Math::Length(dir) < 1e-5f)
                {
                    continue;
                }
                dir = Math::Normalize(dir);
                const Vec3 n1(0.0f, 0.0f, 1.0f);
                const Vec3 n2 = Math::Normalize(Math::Cross(dir, n1));
                const auto ringPoint = [&](const Vec3& p, float r, int i)
                {
                    const float t = 6.2831853f * static_cast<float>(i) / static_cast<float>(kBoltSides);
                    return place(p + (n1 * std::cos(t) + n2 * std::sin(t)) * r);
                };
                std::uint32_t ring[2][kBoltSides];
                for (int end = 0; end < 2; ++end)
                {
                    for (int i = 0; i < kBoltSides; ++i)
                    {
                        Render::Vertex v;
                        v.position = ringPoint(end == 0 ? pa : pb, end == 0 ? a.halfWidth : b.halfWidth, i);
                        v.normal = normal;
                        v.texCoord = uv;
                        ring[end][i] = mesh.AddVertex(v);
                    }
                }
                const Vec3 axisMid = place((pa + pb) * 0.5f);
                const auto tri = [&](std::uint32_t i0, std::uint32_t i1, std::uint32_t i2, const Vec3& p0,
                                     const Vec3& p1, const Vec3& p2)
                {
                    const Vec3 outward = (p0 + p1 + p2) * (1.0f / 3.0f) - axisMid;
                    if (Math::Dot(Math::Cross(p1 - p0, p2 - p0), outward) > 0.0f)
                    {
                        mesh.AddTriangle(i0, i2, i1);
                    }
                    else
                    {
                        mesh.AddTriangle(i0, i1, i2);
                    }
                };
                for (int i = 0; i < kBoltSides; ++i)
                {
                    const int j = (i + 1) % kBoltSides;
                    const Vec3 a0 = ringPoint(pa, a.halfWidth, i), a1 = ringPoint(pa, a.halfWidth, j);
                    const Vec3 b0 = ringPoint(pb, b.halfWidth, i), b1 = ringPoint(pb, b.halfWidth, j);
                    tri(ring[0][i], ring[0][j], ring[1][j], a0, a1, b1);
                    tri(ring[0][i], ring[1][j], ring[1][i], a0, b1, b0);
                }
            }
        }
    }

    inline void AppendBoltCell(Render::MeshBuilder& mesh, const Math::Vec3& center,
                               int frame, const Render::UvRect& tile, float yawRadians)
    {
        using Math::Vec2;
        using Math::Vec3;
        frame = std::clamp(frame, 0, 2);
        const auto& core = kBoltCoreTexel[static_cast<std::size_t>(frame)];
        const Vec2 uv(tile.u0 + core[0] * (tile.u1 - tile.u0), tile.v0 + core[1] * (tile.v1 - tile.v0));
        const Vec3 lit = Math::Normalize(
            Vec3(-kTerrainLight.directionX, -kTerrainLight.directionY, -kTerrainLight.directionZ));
        const float c = std::cos(yawRadians), s = std::sin(yawRadians);
        AppendPolylineTubes(mesh, kBoltPoints.data(), kBoltPolylines.data(), kBoltFrames[static_cast<std::size_t>(frame)],
                            uv, lit, [&](const Vec3& p)
                            { return Vec3(center.x + p.x * c + p.z * s, center.y + p.y, center.z - p.x * s + p.z * c); });
    }

    // A cell's bolt turn about the vertical, from its place (so it holds still between frames).
    [[nodiscard]] inline float BoltCellYaw(int x, int y, int z) noexcept
    {
        const std::uint32_t h = static_cast<std::uint32_t>(x) * 73856093u ^ static_cast<std::uint32_t>(z) * 19349663u ^
                                static_cast<std::uint32_t>(y / 8) * 83492791u;
        return static_cast<float>(h % 360u) * 0.0174533f;
    }
}
