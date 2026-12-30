#pragma once

#include <GalaxyEggbert/Math/Color.hpp>
#include <GalaxyEggbert/Math/Vector.hpp>
#include <GalaxyEggbert/Render/Mesh.hpp>
#include <GalaxyEggbert/Render/MeshData.hpp>
#include <GalaxyEggbert/Render/VertexLayout.hpp>

#include <GalaxyEggbert/Game/TerrainLighting.hpp>

#include <memory>

namespace GalaxyEggbert::Game
{
    // Every textured shape of the game -- terrain, cube objects, HUD and editor quads -- starts from
    // one of these builders: positions and texture coordinates only...
    [[nodiscard]] inline Render::MeshBuilder MakeTexturedMeshBuilder()
    {
        return Render::MeshBuilder({.normals = false, .colors = false, .texCoords = true});
    }

    // ...or with face normals too, for what is drawn lit: the terrain and the cube objects
    // standing in it (TerrainLighting.hpp). Upload with UploadLitTexturedMesh().
    [[nodiscard]] inline Render::MeshBuilder MakeLitTexturedMeshBuilder()
    {
        return Render::MeshBuilder({.normals = true, .colors = false, .texCoords = true});
    }

    [[nodiscard]] inline Render::Vertex TexturedVertex(const Math::Vec3& position, const Math::Vec2& uv)
    {
        Render::Vertex vertex;
        vertex.position = position;
        vertex.texCoord = uv;
        return vertex;
    }

    // A box of `size` centered on `center`: the corner arithmetic every cube
    // here has always used (center -/+ size * 0.5).
    inline void AddCenteredBox(Render::MeshBuilder& mesh,
                               const Math::Vec3& center,
                               const Math::Vec3& size,
                               const Render::BoxFaces& faces)
    {
        const Math::Vec3 half = size * 0.5f;
        mesh.AddBox(center - half, center + half, faces);
    }

    // The same with one texture region on all six faces.
    inline void AddCenteredBox(Render::MeshBuilder& mesh,
                               const Math::Vec3& center,
                               const Math::Vec3& size,
                               const Render::UvRect& uv)
    {
        Render::BoxFaces faces;
        faces.fill(Render::BoxFaceStyle{true, uv});
        AddCenteredBox(mesh, center, size, faces);
    }

    // An open cube's inner faces must survive back-face culling. Each face has its own
    // reverse-wound copy with upright UVs; this leaves the global rasterizer unchanged.
    inline void AddDoubleSidedCenteredBox(Render::MeshBuilder& mesh,
        const Math::Vec3& center, const Render::BoxFaces& faces)
    {
        using V=Math::Vec3;
        using UV=Math::Vec2;
        const V normals[]={{0,0,1},{0,0,-1},{1,0,0},{-1,0,0},{0,1,0},{0,-1,0}};
        const V right[]={{1,0,0},{-1,0,0},{0,0,-1},{0,0,1},{1,0,0},{1,0,0}};
        const V up[]={{0,1,0},{0,1,0},{0,1,0},{0,1,0},{0,0,-1},{0,0,1}};
        for (int face=0;face<6;++face)
        {
            if (!faces[face].visible) continue;
            const auto c=center+normals[face]*.5f,r=right[face]*.5f,u=up[face]*.5f;
            const auto& uv=faces[face].uv;
            mesh.AddDoubleSidedQuad({c-r-u,c+r-u,c+r+u,c-r+u},
                {UV(uv.u0,uv.v1),UV(uv.u1,uv.v1),UV(uv.u1,uv.v0),UV(uv.u0,uv.v0)});
        }
    }

    // Uploads a mesh with at least one triangle (Render::Mesh rejects an empty one; callers check
    // Mesh().Empty() first).
    [[nodiscard]] inline std::unique_ptr<Render::Mesh> UploadTexturedMesh(const Render::MeshData& mesh)
    {
        return std::make_unique<Render::Mesh>(mesh, Render::VertexLayout::PositionTexture);
    }

    // Uploads a MakeLitTexturedMeshBuilder() mesh for the terrain's cutout pass, which has no lights:
    // each vertex coloured with the brightness kTerrainLight gives its normal, so it is lit as
    // UploadLitTexturedMesh()'s meshes are.
    [[nodiscard]] inline std::unique_ptr<Render::Mesh> UploadBakedLitTexturedMesh(Render::MeshData mesh)
    {
        // A mesh that already has colours (the 3D effects' ambient occlusion) keeps them as a factor.
        const bool occluded = mesh.colors.size() == mesh.positions.size();
        mesh.colors.resize(mesh.positions.size());
        for (std::size_t i = 0; i < mesh.normals.size() && i < mesh.colors.size(); ++i)
        {
            const auto& normal = mesh.normals[i];
            float brightness = TerrainFaceBrightness(normal.x, normal.y, normal.z);
            if (occluded)
            {
                brightness *= static_cast<float>(mesh.colors[i].r) / 255.0f;
            }
            mesh.colors[i] = Math::Color::FromUnit(brightness, brightness, brightness);
        }
        return std::make_unique<Render::Mesh>(mesh, Render::VertexLayout::PositionColorTexture);
    }

    // Uploads a MakeLitTexturedMeshBuilder() mesh.
    [[nodiscard]] inline std::unique_ptr<Render::Mesh> UploadLitTexturedMesh(const Render::MeshData& mesh)
    {
        return std::make_unique<Render::Mesh>(mesh, Render::VertexLayout::PositionNormalTexture);
    }
}
