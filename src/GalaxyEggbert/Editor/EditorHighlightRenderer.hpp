#pragma once

#include <GalaxyEggbert/Math/Color.hpp>
#include <GalaxyEggbert/Math/Vector.hpp>
#include <GalaxyEggbert/Render/Camera.hpp>
#include <GalaxyEggbert/Render/Device.hpp>
#include <GalaxyEggbert/Render/Material.hpp>
#include <GalaxyEggbert/Render/Mesh.hpp>
#include <GalaxyEggbert/Game/TexturedMesh.hpp>

#include <memory>

namespace GalaxyEggbert::Editor
{
    // Translucent overlay tracking either a single block the editor's
    // raycast currently aims at (plan.md EDITOR-102) or a box-fill
    // selection spanning two corners (plan.md EDITOR-105). Rebuilds its
    // mesh only when the shown bounds actually change -- matches this
    // codebase's "rebuild the whole mesh on change, no in-place update
    // API" convention (see TerrainRenderer's own class comment).
    class EditorHighlightRenderer
    {
    public:
        // Shows a highlight cube centered at the given RENDER-SPACE
        // position -- matches TerrainRenderer's own block-center
        // convention exactly (integer grid index N renders at N, spanning
        // [N-0.5, N+0.5), not [N, N+1)). A no-op rebuild if this is the
        // same cell already shown.
        void ShowCell(float centerX, float centerY, float centerZ);

        // Shows a box spanning the two given RENDER-SPACE block centers
        // (inclusive on both ends, same block-center convention as
        // ShowCell -- a single-cell box has min==max). A no-op rebuild if
        // the same bounds are already shown. Drawn in a distinct color
        // from the single-cell crosshair so a box-fill selection reads as
        // clearly different from ordinary block picking.
        void ShowBox(float minCenterX, float minCenterY, float minCenterZ,
                     float maxCenterX, float maxCenterY, float maxCenterZ);

        // Shows a highlight cube centered at the given RENDER-SPACE
        // position, marking whichever MoveObject the world editor's object
        // tool (G/T/Delete, plan.md EDITOR-110) currently has selected --
        // same block-center convention as ShowCell, a distinct color from
        // both ShowCell's crosshair and ShowBox's fill overlay. Callers use
        // a SEPARATE instance of this class for this (this class tracks
        // only one set of bounds at a time), so a selection highlight can
        // stay visible at the same time as the aim-crosshair/box overlay.
        void ShowSelectedObject(float centerX, float centerY, float centerZ);

        // Hides the highlight (Draw() becomes a no-op) until ShowCell()/ShowBox() is called again.
        void Hide() noexcept;

        void Draw(Render::Device& device,
                  const Render::Camera& camera);

    private:
        void Rebuild(float minCenterX, float minCenterY, float minCenterZ,
                    float maxCenterX, float maxCenterY, float maxCenterZ,
                    float r, float g, float b);

        Render::Material material_;
        std::unique_ptr<Render::Mesh> mesh_;
        // ShowCell's opaque edges: the box's twelve edges as lines.
        Render::Lines edgeLines_;
        Math::Vec3 boxCenter_;
        Math::Vec3 boxSize_;
        Math::Color edgeColor_;
        bool visible_ = false;
        bool hasEdges_ = false;
        bool hasLastBounds_ = false;
        float lastMinX_ = 0.0f, lastMinY_ = 0.0f, lastMinZ_ = 0.0f;
        float lastMaxX_ = 0.0f, lastMaxY_ = 0.0f, lastMaxZ_ = 0.0f;
    };
}
