#include "EditorHighlightRenderer.hpp"

#include <GalaxyEggbert/Math/Color.hpp>
#include <GalaxyEggbert/Math/Matrix.hpp>
#include <GalaxyEggbert/Math/Vector.hpp>
#include <GalaxyEggbert/Render/Camera.hpp>
#include <GalaxyEggbert/Render/Device.hpp>
#include <GalaxyEggbert/Render/Material.hpp>
#include <GalaxyEggbert/Render/MeshData.hpp>
#include <GalaxyEggbert/Game/TexturedMesh.hpp>

namespace GalaxyEggbert::Editor
{
    namespace
    {
        // Slightly larger than a real 1x1x1 block so the single-cell
        // highlight doesn't z-fight with the actual terrain face it's
        // tracking.
        constexpr float kCellHighlightPadding = 0.10f;
    }

    void EditorHighlightRenderer::ShowCell(float centerX, float centerY, float centerZ)
    {
        const float half = 0.5f + kCellHighlightPadding * 0.5f;
        // Cyan marks the cell Place writes to; red belongs to the edit selection.
        Rebuild(centerX - half, centerY - half, centerZ - half,
                centerX + half, centerY + half, centerZ + half,
                0.05f, 0.85f, 1.0f);
        hasEdges_ = true;
    }

    void EditorHighlightRenderer::ShowBox(float minCenterX, float minCenterY, float minCenterZ,
                                            float maxCenterX, float maxCenterY, float maxCenterZ)
    {
        const float half = 0.5f + kCellHighlightPadding * 0.5f;
        // Translucent yellow -- visually distinct from the single-cell
        // cyan crosshair, so a box-fill selection reads as clearly
        // different from ordinary block picking.
        Rebuild(minCenterX - half, minCenterY - half, minCenterZ - half,
                maxCenterX + half, maxCenterY + half, maxCenterZ + half,
                1.0f, 0.9f, 0.2f);
        hasEdges_ = false;
    }

    void EditorHighlightRenderer::ShowSelectedObject(float centerX, float centerY, float centerZ)
    {
        const float half = 0.5f + kCellHighlightPadding * 0.5f;
        // Red selection, matching the tint on the actual selected model.
        Rebuild(centerX - half, centerY - half, centerZ - half,
                centerX + half, centerY + half, centerZ + half,
                1.0f, 0.05f, 0.05f);
        hasEdges_ = true;
    }

    void EditorHighlightRenderer::Rebuild(float minX, float minY, float minZ,
                                            float maxX, float maxY, float maxZ,
                                            float r, float g, float b)
    {
        if (visible_ && hasLastBounds_ &&
            minX == lastMinX_ && minY == lastMinY_ && minZ == lastMinZ_ &&
            maxX == lastMaxX_ && maxY == lastMaxY_ && maxZ == lastMaxZ_)
        {
            return; // same bounds already shown -- no rebuild needed
        }

        material_.diffuse = Math::Vec3(r, g, b);

        const Math::Vec3 center(
            (minX + maxX) * 0.5f, (minY + maxY) * 0.5f, (minZ + maxZ) * 0.5f);
        const Math::Vec3 size(maxX - minX, maxY - minY, maxZ - minZ);

        auto mesh = Game::MakeTexturedMeshBuilder();
        Game::AddCenteredBox(mesh, center, size, Render::UvRect::Full());
        mesh_ = Game::UploadTexturedMesh(mesh.Mesh());
        boxCenter_ = center;
        boxSize_ = size;
        edgeColor_ = Math::Color::FromUnit(r, g, b);

        lastMinX_ = minX; lastMinY_ = minY; lastMinZ_ = minZ;
        lastMaxX_ = maxX; lastMaxY_ = maxY; lastMaxZ_ = maxZ;
        hasLastBounds_ = true;
        visible_ = true;
    }

    void EditorHighlightRenderer::Hide() noexcept
    {
        visible_ = false;
    }

    void EditorHighlightRenderer::Draw(Render::Device& device,
                                         const Render::Camera& camera)
    {
        if (!visible_ || !mesh_)
        {
            return;
        }

        using Render::Blend;
        using Render::Depth;

        material_.world = Math::Mat4::Identity();
        material_.view = camera.View();
        material_.projection = camera.Projection();

        device.state.blend = Blend::Alpha;
        device.state.depth = Depth::ReadOnly;
        material_.alpha = hasEdges_ ? 0.08f : 0.35f;
        mesh_->Draw(device, material_);
        if (hasEdges_)
        {
            edgeLines_.Clear();
            edgeLines_.AddBox(boxCenter_, boxSize_, edgeColor_);
            edgeLines_.Draw(device, camera.View(), camera.Projection());
        }
        device.state.depth = Depth::ReadWrite;
        device.state.blend = Blend::Opaque;
    }
}
