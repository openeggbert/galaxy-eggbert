#pragma once

#include <GalaxyEggbert/Game/TexturedMesh.hpp>

#include <GalaxyEggbert/Render/Device.hpp>
#include <GalaxyEggbert/Render/Mesh.hpp>
#include <GalaxyEggbert/Render/MeshData.hpp>
#include <GalaxyEggbert/Render/Paint.hpp>
#include <GalaxyEggbert/Render/VertexLayout.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace GalaxyEggbert::Game
{
    // The most vertices one terrain buffer holds. A world whose terrain has more (an editor world can)
    // is uploaded in parts of at most this many: a graphics driver or a browser may refuse one huge
    // buffer, and never several of this size (D47).
    constexpr std::size_t kMaxVerticesPerMeshPart = std::size_t{1} << 20;

    // `mesh` cut into meshes of at most `maxVertices` vertices each (one when it already
    // fits), its triangles in their order, each part holding the vertices its triangles use
    // with every attribute stream `mesh` has.
    [[nodiscard]] inline std::vector<Render::MeshData> SplitMeshData(
        const Render::MeshData& mesh, std::size_t maxVertices = kMaxVerticesPerMeshPart)
    {
        std::vector<Render::MeshData> parts;
        if (mesh.VertexCount() <= maxVertices || maxVertices < 3)
        {
            parts.push_back(mesh);
            return parts;
        }
        // remap[v]: v's index in the part being built, valid while owner[v] names that part.
        std::vector<std::uint32_t> remap(mesh.VertexCount(), 0);
        std::vector<std::size_t> owner(mesh.VertexCount(), SIZE_MAX);
        const auto copyVertex = [&mesh](Render::MeshData& part, std::uint32_t v)
        {
            part.positions.push_back(mesh.positions[v]);
            if (!mesh.normals.empty()) part.normals.push_back(mesh.normals[v]);
            if (!mesh.colors.empty()) part.colors.push_back(mesh.colors[v]);
            if (!mesh.texCoords.empty()) part.texCoords.push_back(mesh.texCoords[v]);
        };
        parts.emplace_back();
        for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3)
        {
            std::size_t fresh = 0;
            for (std::size_t k = 0; k < 3; ++k)
            {
                fresh += owner[mesh.indices[t + k]] == parts.size() - 1 ? 0 : 1;
            }
            if (parts.back().VertexCount() + fresh > maxVertices)
            {
                parts.emplace_back();
            }
            auto& part = parts.back();
            const std::size_t partId = parts.size() - 1;
            for (std::size_t k = 0; k < 3; ++k)
            {
                const std::uint32_t v = mesh.indices[t + k];
                if (owner[v] != partId)
                {
                    owner[v] = partId;
                    remap[v] = static_cast<std::uint32_t>(part.positions.size());
                    copyVertex(part, v);
                }
                part.indices.push_back(remap[v]);
            }
        }
        return parts;
    }

    // A mesh uploaded as one or more GPU meshes (SplitMeshData), drawn and counted as one.
    class MeshParts
    {
    public:
        explicit MeshParts(std::vector<std::unique_ptr<Render::Mesh>> parts) : m_parts(std::move(parts)) {}

        void Draw(Render::Device& device, Render::Paint& paint) const
        {
            for (const auto& part : m_parts)
            {
                part->Draw(device, paint);
            }
        }

        [[nodiscard]] int VertexCount() const noexcept
        {
            std::size_t count = 0;
            for (const auto& part : m_parts) count += part->VertexCount();
            return static_cast<int>(count);
        }

        [[nodiscard]] int TriangleCount() const noexcept
        {
            std::size_t count = 0;
            for (const auto& part : m_parts) count += part->TriangleCount();
            return static_cast<int>(count);
        }

    private:
        std::vector<std::unique_ptr<Render::Mesh>> m_parts;
    };

    // Uploads a mesh of any size: `upload` makes the Render::Mesh of one part.
    template <typename Upload>
    [[nodiscard]] std::unique_ptr<MeshParts> UploadInParts(const Render::MeshData& mesh, Upload upload)
    {
        std::vector<std::unique_ptr<Render::Mesh>> parts;
        if (mesh.VertexCount() <= kMaxVerticesPerMeshPart)
        {
            parts.push_back(upload(mesh)); // the usual case, without a copy
        }
        else
        {
            for (const auto& part : SplitMeshData(mesh))
            {
                parts.push_back(upload(part));
            }
        }
        return std::make_unique<MeshParts>(std::move(parts));
    }

    [[nodiscard]] inline std::unique_ptr<MeshParts> UploadLitTexturedMeshParts(const Render::MeshData& mesh)
    {
        return UploadInParts(mesh, UploadLitTexturedMesh);
    }

    // A lit mesh with a colour per vertex (the 3D effects' ambient occlusion).
    [[nodiscard]] inline std::unique_ptr<MeshParts> UploadLitColoredTexturedMeshParts(const Render::MeshData& mesh)
    {
        return UploadInParts(mesh, [](const Render::MeshData& part) {
            return std::make_unique<Render::Mesh>(part, Render::VertexLayout::PositionNormalColorTexture);
        });
    }

    [[nodiscard]] inline std::unique_ptr<MeshParts> UploadBakedLitTexturedMeshParts(const Render::MeshData& mesh)
    {
        return UploadInParts(mesh, UploadBakedLitTexturedMesh);
    }
}
