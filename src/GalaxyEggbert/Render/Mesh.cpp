#include <GalaxyEggbert/Render/Mesh.hpp>

#include <GalaxyEggbert/Render/Device.hpp>
#include <GalaxyEggbert/Render/Material.hpp>
#include <GalaxyEggbert/Render/MeshData.hpp>
#include <GalaxyEggbert/Render/Paint.hpp>

#include <algorithm>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace GalaxyEggbert::Render
{
    using namespace metagl;

    namespace
    {
        [[nodiscard]] std::vector<std::byte> Pack(const MeshData& data, VertexLayout layout)
        {
            const std::size_t count = data.VertexCount();
            if ((HasNormals(layout) && data.normals.size() != count) || (HasColors(layout) && data.colors.size() != count) ||
                (HasTexCoords(layout) && data.texCoords.size() != count) || layout == VertexLayout::Skinned)
            {
                throw std::invalid_argument("Mesh: the data lack an attribute of the layout");
            }
            std::vector<std::byte> bytes(count * static_cast<std::size_t>(StrideOf(layout)));
            std::byte* at = bytes.data();
            const auto put = [&at](const auto& value)
            {
                std::memcpy(at, &value, sizeof value);
                at += sizeof value;
            };
            for (std::size_t i = 0; i < count; ++i)
            {
                put(data.positions[i]);
                if (HasNormals(layout)) put(data.normals[i]);
                if (HasColors(layout)) put(data.colors[i]);
                if (HasTexCoords(layout)) put(data.texCoords[i]);
            }
            return bytes;
        }

        // Tells the vertex array in use where each attribute lies in the vertex buffer in use.
        void DescribeVertices(VertexLayout layout)
        {
            const GLsizei stride = StrideOf(layout);
            std::size_t offset = 0;
            const auto describe = [&](GLint location, GLint count, DataType type, bool fraction, std::size_t bytes)
            {
                glEnableVertexAttribArray(AttribLocation(location));
                glVertexAttribPointer(AttribLocation(location), count, type, fraction ? GL_TRUE : GL_FALSE, stride,
                                      reinterpret_cast<const void*>(offset));
                offset += bytes;
            };
            describe(0, 3, DataType::Float, false, 12);
            if (HasNormals(layout)) describe(1, 3, DataType::Float, false, 12);
            if (HasColors(layout)) describe(2, 4, DataType::UnsignedByte, true, 4);
            if (HasTexCoords(layout)) describe(3, 2, DataType::Float, false, 8);
            if (layout == VertexLayout::Skinned)
            {
                describe(4, 4, DataType::Float, false, 16);
                describe(5, 4, DataType::UnsignedByte, false, 4);
            }
        }
    }

    Mesh::Mesh(const MeshData& data, VertexLayout layout) : Mesh(Pack(data, layout), layout, data.indices) {}

    Mesh::Mesh(std::span<const std::byte> vertices, VertexLayout layout, std::span<const std::uint32_t> indices)
        : layout_(layout), vertexCount_(vertices.size() / static_cast<std::size_t>(StrideOf(layout))),
          indexCount_(indices.size())
    {
        if (vertices.empty() || indices.empty())
        {
            throw std::invalid_argument("Mesh: no triangles");
        }
        if (KeepsSources())
        {
            sourceVertices_.assign(vertices.begin(), vertices.end());
            sourceIndices_.assign(indices.begin(), indices.end());
        }
        Create(vertices, indices);
    }

    Mesh::~Mesh()
    {
        if (CanUseGl())
        {
            glDeleteVertexArrays(1, &array_);
            glDeleteBuffers(1, &vertexBuffer_);
            glDeleteBuffers(1, &indexBuffer_);
        }
    }

    void Mesh::OnContextLost()
    {
        array_ = {};
        vertexBuffer_ = {};
        indexBuffer_ = {};
    }

    void Mesh::OnContextRestored()
    {
        Create(sourceVertices_, sourceIndices_);
    }

    void Mesh::Create(std::span<const std::byte> vertices, std::span<const std::uint32_t> indices)
    {
        if (!CanUseGl())
        {
            return; // OnContextRestored() makes it
        }
        glGenVertexArrays(1, &array_);
        glBindVertexArray(array_);
        glGenBuffers(1, &vertexBuffer_);
        glBindBuffer(BufferTarget::Array, vertexBuffer_);
        glBufferData(BufferTarget::Array, static_cast<GLsizeiptr>(vertices.size()), vertices.data(), BufferUsage::StaticDraw);
        DescribeVertices(layout_);

        glGenBuffers(1, &indexBuffer_);
        glBindBuffer(BufferTarget::ElementArray, indexBuffer_);
        if (std::ranges::max(indices) <= std::numeric_limits<std::uint16_t>::max())
        {
            std::vector<std::uint16_t> narrow(indices.size());
            std::ranges::transform(indices, narrow.begin(), [](std::uint32_t i) { return static_cast<std::uint16_t>(i); });
            indexType_ = IndexType::UnsignedShort;
            glBufferData(BufferTarget::ElementArray, static_cast<GLsizeiptr>(narrow.size() * sizeof(std::uint16_t)),
                         narrow.data(), BufferUsage::StaticDraw);
        }
        else
        {
            indexType_ = IndexType::UnsignedInt;
            glBufferData(BufferTarget::ElementArray, static_cast<GLsizeiptr>(indices.size_bytes()), indices.data(),
                         BufferUsage::StaticDraw);
        }
        glBindVertexArray(VertexArrayId{0});
    }

    void Mesh::Draw(Device& device, Paint& paint) const
    {
        if (!device.CanDraw())
        {
            return;
        }
        device.ApplyState();
        paint.Use(device, layout_, false);
        glBindVertexArray(array_);
        glDrawElements(PrimitiveType::Triangles, static_cast<GLsizei>(indexCount_), indexType_, nullptr);
        glBindVertexArray(VertexArrayId{0});
    }

    void Lines::Add(const Math::Vec3& from, const Math::Vec3& to, const Math::Color& color)
    {
        vertices_.push_back({from, color});
        vertices_.push_back({to, color});
    }

    void Lines::AddBox(const Math::Vec3& center, const Math::Vec3& size, const Math::Color& color)
    {
        const Math::Vec3 a = center - size * 0.5f;
        const Math::Vec3 b = center + size * 0.5f;
        const Math::Vec3 corners[8] = {{a.x, a.y, a.z}, {b.x, a.y, a.z}, {b.x, b.y, a.z}, {a.x, b.y, a.z},
                                       {a.x, a.y, b.z}, {b.x, a.y, b.z}, {b.x, b.y, b.z}, {a.x, b.y, b.z}};
        constexpr int kEdges[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6},
                                       {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
        for (const auto& edge : kEdges)
        {
            Add(corners[edge[0]], corners[edge[1]], color);
        }
    }

    void Lines::Draw(Device& device, const Math::Mat4& view, const Math::Mat4& projection, bool overEverything) const
    {
        if (vertices_.empty() || !device.CanDraw())
        {
            return;
        }
        const DrawState saved = device.state;
        device.state.blend = Blend::Premultiplied;
        device.state.depth = overEverything ? Depth::Off : Depth::ReadOnly;
        device.state.cull = Cull::None;
        device.state.depthBias = {};
        device.ApplyState();

        Material material;
        material.vertexColors = true;
        material.view = view;
        material.projection = projection;
        material.Use(device, VertexLayout::PositionColor, true);

        static_assert(sizeof(Vertex) == 16);
        VertexArrayId array;
        BufferId buffer;
        glGenVertexArrays(1, &array);
        glBindVertexArray(array);
        glGenBuffers(1, &buffer);
        glBindBuffer(BufferTarget::Array, buffer);
        glBufferData(BufferTarget::Array, static_cast<GLsizeiptr>(vertices_.size() * sizeof(Vertex)), vertices_.data(),
                     BufferUsage::StreamDraw);
        DescribeVertices(VertexLayout::PositionColor);
        glDrawArrays(PrimitiveType::Lines, 0, static_cast<GLsizei>(vertices_.size()));
        glBindVertexArray(VertexArrayId{0});
        glDeleteVertexArrays(1, &array);
        glDeleteBuffers(1, &buffer);
        device.state = saved;
    }
}
