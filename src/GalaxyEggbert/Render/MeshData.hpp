#pragma once

#include <GalaxyEggbert/Math/Color.hpp>
#include <GalaxyEggbert/Math/Vector.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

// Triangles in ordinary memory, before they go to the graphics card (Mesh.hpp). No OpenGL here: the
// terrain's builders and their tests work with these alone.
namespace GalaxyEggbert::Render
{
    // A part of a texture: (u0, v0) its left top corner, (u1, v1) its right bottom one, 0 to 1.
    struct UvRect
    {
        float u0 = 0.0f;
        float v0 = 0.0f;
        float u1 = 0.0f;
        float v1 = 0.0f;

        [[nodiscard]] static constexpr UvRect Full() noexcept { return {0.0f, 0.0f, 1.0f, 1.0f}; }
    };

    // One list per attribute. A list is either empty (the mesh has no such attribute) or as long as
    // `positions`. A front face's corners run clockwise.
    struct MeshData
    {
        std::vector<Math::Vec3> positions;
        std::vector<Math::Vec3> normals;
        std::vector<Math::Color> colors;
        std::vector<Math::Vec2> texCoords;
        std::vector<std::uint32_t> indices; // three a triangle

        [[nodiscard]] std::size_t VertexCount() const noexcept { return positions.size(); }
        [[nodiscard]] std::size_t TriangleCount() const noexcept { return indices.size() / 3; }
        [[nodiscard]] bool Empty() const noexcept { return indices.empty(); }

        // Adds the other mesh's triangles. Both must have the same attributes, unless this one is empty.
        void Append(const MeshData& other);
    };

    struct Vertex
    {
        Math::Vec3 position;
        Math::Vec3 normal{0.0f, 1.0f, 0.0f};
        Math::Color color{255, 255, 255, 255};
        Math::Vec2 texCoord;
    };

    enum class BoxFace : std::uint8_t
    {
        PositiveZ,
        NegativeZ,
        PositiveX,
        NegativeX,
        PositiveY,
        NegativeY,
    };

    struct BoxFaceStyle
    {
        bool visible = true;
        UvRect uv = UvRect::Full();
    };

    // Indexed by BoxFace.
    using BoxFaces = std::array<BoxFaceStyle, 6>;

    // The axis a plate's face looks along.
    enum class PlateAxis : std::uint8_t
    {
        Z,
        X,
        Y,
    };

    // Which attributes a builder's mesh has, besides the positions.
    struct MeshAttributes
    {
        bool normals = false;
        bool colors = false;
        bool texCoords = true;
    };

    class MeshBuilder
    {
    public:
        explicit MeshBuilder(MeshAttributes attributes) : attributes_(attributes) {}

        [[nodiscard]] const MeshData& Mesh() const noexcept { return mesh_; }
        // Hands the mesh over; the builder is empty afterwards.
        [[nodiscard]] MeshData Take();

        // The colour of the shapes added from now on (white at first).
        void SetColor(const Math::Color& color) noexcept { color_ = color; }

        // Returns the new vertex's index.
        std::uint32_t AddVertex(const Vertex& vertex);
        void AddTriangle(std::uint32_t a, std::uint32_t b, std::uint32_t c);
        // Corners in order round the quad, clockwise seen from its front.
        void AddQuad(std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d);

        void AddBox(const Math::Vec3& min, const Math::Vec3& max, const BoxFaces& faces);
        // The four corners round a rectangle, seen from both sides; the picture reads right from both.
        void AddDoubleSidedQuad(const std::array<Math::Vec3, 4>& corners, const std::array<Math::Vec2, 4>& texCoords);
        // A thin double-sided rectangle.
        void AddPlate(const Math::Vec3& center, float width, float height, PlateAxis axis,
                      const UvRect& uv = UvRect::Full());
        // Upright double-sided plates through one vertical axis, evenly turned (a plant).
        void AddCrossedPlates(const Math::Vec3& center, float width, float height, int planes = 3,
                              const UvRect& uv = UvRect::Full());
        // A rectangle facing the camera, whose right and up directions are given; turned about its own
        // centre by `rotation` radians, counter-clockwise as the camera sees it.
        void AddBillboard(const Math::Vec3& center, const Math::Vec2& size, const Math::Vec3& cameraRight,
                          const Math::Vec3& cameraUp, const UvRect& uv = UvRect::Full(), float rotation = 0.0f);

    private:
        [[nodiscard]] Vertex ShapeVertex(const Math::Vec3& position, const Math::Vec3& normal,
                                         const Math::Vec2& texCoord) const;

        MeshAttributes attributes_;
        MeshData mesh_;
        Math::Color color_{255, 255, 255, 255};
    };
}
