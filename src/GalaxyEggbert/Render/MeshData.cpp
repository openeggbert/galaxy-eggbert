#include <GalaxyEggbert/Render/MeshData.hpp>

#include <cmath>
#include <stdexcept>
#include <utility>

namespace GalaxyEggbert::Render
{
    using Math::Vec2;
    using Math::Vec3;

    namespace
    {
        template <typename T>
        void AppendList(std::vector<T>& to, const std::vector<T>& from)
        {
            to.insert(to.end(), from.begin(), from.end());
        }
    }

    void MeshData::Append(const MeshData& other)
    {
        if (other.positions.empty())
        {
            return;
        }
        const bool sameAttributes = normals.empty() == other.normals.empty() &&
                                    colors.empty() == other.colors.empty() &&
                                    texCoords.empty() == other.texCoords.empty();
        if (!positions.empty() && !sameAttributes)
        {
            throw std::invalid_argument("MeshData::Append: the meshes have different attributes");
        }
        const auto base = static_cast<std::uint32_t>(positions.size());
        AppendList(positions, other.positions);
        AppendList(normals, other.normals);
        AppendList(colors, other.colors);
        AppendList(texCoords, other.texCoords);
        indices.reserve(indices.size() + other.indices.size());
        for (const std::uint32_t index : other.indices)
        {
            indices.push_back(base + index);
        }
    }

    MeshData MeshBuilder::Take()
    {
        return std::exchange(mesh_, MeshData{});
    }

    std::uint32_t MeshBuilder::AddVertex(const Vertex& vertex)
    {
        mesh_.positions.push_back(vertex.position);
        if (attributes_.normals)
        {
            mesh_.normals.push_back(vertex.normal);
        }
        if (attributes_.colors)
        {
            mesh_.colors.push_back(vertex.color);
        }
        if (attributes_.texCoords)
        {
            mesh_.texCoords.push_back(vertex.texCoord);
        }
        return static_cast<std::uint32_t>(mesh_.positions.size() - 1);
    }

    void MeshBuilder::AddTriangle(std::uint32_t a, std::uint32_t b, std::uint32_t c)
    {
        const std::size_t count = mesh_.positions.size();
        if (a >= count || b >= count || c >= count)
        {
            throw std::out_of_range("MeshBuilder::AddTriangle: there is no such vertex");
        }
        mesh_.indices.insert(mesh_.indices.end(), {a, b, c});
    }

    void MeshBuilder::AddQuad(std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d)
    {
        AddTriangle(a, b, c);
        AddTriangle(a, c, d);
    }

    Vertex MeshBuilder::ShapeVertex(const Vec3& position, const Vec3& normal, const Vec2& texCoord) const
    {
        return {position, normal, color_, texCoord};
    }

    void MeshBuilder::AddBox(const Vec3& min, const Vec3& max, const BoxFaces& faces)
    {
        struct Face
        {
            Vec3 corners[4]; // left top, right top, right bottom, left bottom, seen from outside
            Vec3 normal;
        };
        // In BoxFace's order.
        const Face table[6] = {
            {{{min.x, max.y, max.z}, {max.x, max.y, max.z}, {max.x, min.y, max.z}, {min.x, min.y, max.z}}, {0, 0, 1}},
            {{{max.x, max.y, min.z}, {min.x, max.y, min.z}, {min.x, min.y, min.z}, {max.x, min.y, min.z}}, {0, 0, -1}},
            {{{max.x, max.y, max.z}, {max.x, max.y, min.z}, {max.x, min.y, min.z}, {max.x, min.y, max.z}}, {1, 0, 0}},
            {{{min.x, max.y, min.z}, {min.x, max.y, max.z}, {min.x, min.y, max.z}, {min.x, min.y, min.z}}, {-1, 0, 0}},
            {{{min.x, max.y, min.z}, {max.x, max.y, min.z}, {max.x, max.y, max.z}, {min.x, max.y, max.z}}, {0, 1, 0}},
            {{{min.x, min.y, max.z}, {max.x, min.y, max.z}, {max.x, min.y, min.z}, {min.x, min.y, min.z}}, {0, -1, 0}},
        };
        for (std::size_t f = 0; f < faces.size(); ++f)
        {
            if (!faces[f].visible)
            {
                continue;
            }
            const Face& face = table[f];
            const UvRect& uv = faces[f].uv;
            const auto leftTop = AddVertex(ShapeVertex(face.corners[0], face.normal, {uv.u0, uv.v0}));
            const auto rightTop = AddVertex(ShapeVertex(face.corners[1], face.normal, {uv.u1, uv.v0}));
            const auto rightBottom = AddVertex(ShapeVertex(face.corners[2], face.normal, {uv.u1, uv.v1}));
            const auto leftBottom = AddVertex(ShapeVertex(face.corners[3], face.normal, {uv.u0, uv.v1}));
            AddQuad(leftTop, rightTop, rightBottom, leftBottom);
        }
    }

    void MeshBuilder::AddDoubleSidedQuad(const std::array<Vec3, 4>& corners, const std::array<Vec2, 4>& texCoords)
    {
        const Vec3 normal = Math::Normalize(Math::Cross(corners[2] - corners[0], corners[1] - corners[0]));
        // Each side has its own four vertices: its own normal, and the picture turned round for the
        // side that would otherwise show it mirrored.
        const std::array<Vec2, 4> mirrored = {texCoords[1], texCoords[0], texCoords[3], texCoords[2]};
        std::array<std::uint32_t, 4> front{};
        std::array<std::uint32_t, 4> back{};
        for (std::size_t i = 0; i < corners.size(); ++i)
        {
            front[i] = AddVertex(ShapeVertex(corners[i], normal, mirrored[i]));
        }
        AddTriangle(front[0], front[1], front[2]);
        AddTriangle(front[0], front[2], front[3]);
        for (std::size_t i = 0; i < corners.size(); ++i)
        {
            back[i] = AddVertex(ShapeVertex(corners[i], -normal, texCoords[i]));
        }
        AddTriangle(back[0], back[2], back[1]);
        AddTriangle(back[0], back[3], back[2]);
    }

    void MeshBuilder::AddPlate(const Vec3& center, float width, float height, PlateAxis axis, const UvRect& uv)
    {
        const float w = width * 0.5f;
        const float h = height * 0.5f;
        const Vec3& c = center;
        std::array<Vec3, 4> corners;
        switch (axis)
        {
            case PlateAxis::Z:
                corners = {Vec3(c.x - w, c.y - h, c.z), Vec3(c.x + w, c.y - h, c.z), Vec3(c.x + w, c.y + h, c.z),
                           Vec3(c.x - w, c.y + h, c.z)};
                break;
            case PlateAxis::X:
                corners = {Vec3(c.x, c.y - h, c.z - w), Vec3(c.x, c.y - h, c.z + w), Vec3(c.x, c.y + h, c.z + w),
                           Vec3(c.x, c.y + h, c.z - w)};
                break;
            case PlateAxis::Y:
                corners = {Vec3(c.x - w, c.y, c.z + h), Vec3(c.x + w, c.y, c.z + h), Vec3(c.x + w, c.y, c.z - h),
                           Vec3(c.x - w, c.y, c.z - h)};
                break;
        }
        AddDoubleSidedQuad(corners, {Vec2{uv.u0, uv.v1}, Vec2{uv.u1, uv.v1}, Vec2{uv.u1, uv.v0}, Vec2{uv.u0, uv.v0}});
    }

    void MeshBuilder::AddCrossedPlates(const Vec3& center, float width, float height, int planes, const UvRect& uv)
    {
        if (planes < 1)
        {
            throw std::invalid_argument("MeshBuilder::AddCrossedPlates: at least one plate");
        }
        constexpr float kPi = 3.14159265358979323846f;
        const float halfWidth = width * 0.5f;
        const float halfHeight = height * 0.5f;
        const Vec3& c = center;
        const float step = 180.0f / static_cast<float>(planes);
        for (int i = 0; i < planes; ++i)
        {
            const float angle = static_cast<float>(i) * step * kPi / 180.0f;
            const float dx = std::cos(angle) * halfWidth;
            const float dz = std::sin(angle) * halfWidth;
            AddDoubleSidedQuad(
                {Vec3(c.x - dx, c.y - halfHeight, c.z - dz), Vec3(c.x + dx, c.y - halfHeight, c.z + dz),
                 Vec3(c.x + dx, c.y + halfHeight, c.z + dz), Vec3(c.x - dx, c.y + halfHeight, c.z - dz)},
                {Vec2{uv.u0, uv.v1}, Vec2{uv.u1, uv.v1}, Vec2{uv.u1, uv.v0}, Vec2{uv.u0, uv.v0}});
        }
    }

    void MeshBuilder::AddBillboard(const Vec3& center, const Vec2& size, const Vec3& cameraRight,
                                   const Vec3& cameraUp, const UvRect& uv, float rotation)
    {
        const Vec2 corners[4] = {{0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}};
        const Vec2 texCoords[4] = {{uv.u0, uv.v1}, {uv.u1, uv.v1}, {uv.u1, uv.v0}, {uv.u0, uv.v0}};
        const float cosine = std::cos(rotation);
        const float sine = std::sin(rotation);
        const Vec3 normal = Math::Normalize(Math::Cross(cameraRight, cameraUp));
        std::array<std::uint32_t, 4> index{};
        for (std::size_t i = 0; i < index.size(); ++i)
        {
            const float right = (corners[i].x - 0.5f) * size.x;
            const float up = (corners[i].y - 0.5f) * size.y;
            const float turnedRight = right * cosine - up * sine;
            const float turnedUp = right * sine + up * cosine;
            index[i] = AddVertex(
                ShapeVertex(center + cameraRight * turnedRight + cameraUp * turnedUp, normal, texCoords[i]));
        }
        AddTriangle(index[0], index[2], index[1]);
        AddTriangle(index[0], index[3], index[2]);
    }
}
