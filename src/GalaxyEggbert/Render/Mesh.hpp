#pragma once

#include <GalaxyEggbert/Math/Color.hpp>
#include <GalaxyEggbert/Math/Matrix.hpp>
#include <GalaxyEggbert/Math/Vector.hpp>
#include <GalaxyEggbert/Render/GpuResource.hpp>
#include <GalaxyEggbert/Render/VertexLayout.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace GalaxyEggbert::Render
{
    class Device;
    class Paint;
    struct MeshData;

    // Triangles on the graphics card. They do not change: make a new mesh for new ones.
    class Mesh : private GpuResource
    {
    public:
        // The data must have the layout's attributes and at least one triangle (std::invalid_argument).
        Mesh(const MeshData& data, VertexLayout layout);
        // Vertices already packed as the layout says.
        Mesh(std::span<const std::byte> vertices, VertexLayout layout, std::span<const std::uint32_t> indices);
        ~Mesh() override;
        Mesh(const Mesh&) = delete;
        Mesh& operator=(const Mesh&) = delete;

        [[nodiscard]] std::size_t VertexCount() const noexcept { return vertexCount_; }
        [[nodiscard]] std::size_t TriangleCount() const noexcept { return indexCount_ / 3; }

        void Draw(Device& device, Paint& paint) const;

    private:
        void OnContextLost() override;
        void OnContextRestored() override;
        void Create(std::span<const std::byte> vertices, std::span<const std::uint32_t> indices);

        VertexLayout layout_;
        std::size_t vertexCount_ = 0;
        std::size_t indexCount_ = 0;
        metagl::IndexType indexType_{};
        metagl::VertexArrayId array_;
        metagl::BufferId vertexBuffer_;
        metagl::BufferId indexBuffer_;
        std::vector<std::byte> sourceVertices_; // both kept only when GpuResource::KeepsSources()
        std::vector<std::uint32_t> sourceIndices_;
    };

    // Lines one pixel wide, for the editor's aids. Collect them, then draw them all at once.
    class Lines
    {
    public:
        void Clear() noexcept { vertices_.clear(); }
        [[nodiscard]] bool Empty() const noexcept { return vertices_.empty(); }

        void Add(const Math::Vec3& from, const Math::Vec3& to, const Math::Color& color);
        // The twelve edges of a box.
        void AddBox(const Math::Vec3& center, const Math::Vec3& size, const Math::Color& color);

        // Behind what is nearer, unless `overEverything`.
        void Draw(Device& device, const Math::Mat4& view, const Math::Mat4& projection, bool overEverything = false) const;

    private:
        struct Vertex
        {
            Math::Vec3 position;
            Math::Color color;
        };
        std::vector<Vertex> vertices_;
    };
}
