#pragma once

// WorldRenderer -- draws the 3D world from a SceneFrame (SceneFrame.hpp: what to draw; this: how).
// It holds what drawing needs from frame to frame (the per-frame meshes, the decals' material, the
// editor's tint texture); the content it draws with -- the loaded materials, textures, models and the
// terrain's meshes -- belongs to the game, which lends it each frame (WorldRenderAssets).

#include <GalaxyEggbert/Game/UltraAssets.hpp>
#include <GalaxyEggbert/Game/SceneFrame.hpp>
#include <GalaxyEggbert/Game/SceneShaders.hpp>
#include <GalaxyEggbert/Game/SurfaceShaders.hpp>

#include <GalaxyEggbert/Math/Matrix.hpp>
#include <GalaxyEggbert/Render/Device.hpp>
#include <GalaxyEggbert/Render/Material.hpp>
#include <GalaxyEggbert/Render/Mesh.hpp>
#include <GalaxyEggbert/Render/Texture.hpp>

#include <functional>
#include <unordered_map>
#include <memory>
#include <vector>

namespace GalaxyEggbert::Game
{
    class TerrainRenderer;

    // The game's loaded content the world is drawn with; any of it may be missing (nullptr), and
    // then what it draws is left out, as before.
    struct WorldRenderAssets
    {
        Render::Material* background = nullptr; // its panorama bound
        Render::Material* terrain = nullptr;
        Render::Material* grass = nullptr;
        Render::Material* cubes = nullptr;
        Render::Material* models = nullptr;
        Render::Material* element = nullptr;  // element.png
        Render::Material* objectM = nullptr;  // object-m.png
        Render::Material* explo = nullptr;    // explo.png
        Render::Material* blupi = nullptr;    // blupi.png
        Render::Material* blupi1 = nullptr;   // blupi1.png
        Render::Material* bigDecor = nullptr; // explo.png, big decor
        TerrainRenderer* terrainRenderer = nullptr;
        const UltraSceneAssets* ultra = nullptr; // Ultra's sky, maps and screen occlusion
    };

    struct WorldRenderStatistics
    {
        long long modelDraws = 0;
        long long modelTriangles = 0;
        long long modelsCulled = 0;
    };

    class WorldRenderer
    {
    public:
        // Called once the opaque and translucent terrain, every model and decal are drawn, before the
        // billboards (the place of the game's one-shot terrain check).
        using TerrainDrawnHook = std::function<void(Render::Device&)>;

        void Draw(Render::Device& device, const SceneFrame& frame,
                  const WorldRenderAssets& assets, const TerrainDrawnHook& terrainDrawn = {});
        // Unlit, depth-free aids on the finished image, at every effects level.
        void DrawAids(Render::Device& device, const SceneFrame& frame,
                      const WorldRenderAssets& assets);
        // The 3D effects' shading (its sun's shadow map, for Ultra's fog).
        [[nodiscard]] const SceneShaders& Scene() const noexcept { return m_scene; }
        // Ultra's geometry pass into the bound target (UltraFinish::BeginGeometry): each pixel's normal,
        // depth and mirror. False when there is none (no world, below Ultra, no programs).
        bool DrawGeometry(Render::Device& device, const SceneFrame& frame,
                          const WorldRenderAssets& assets);
        // The 3D effects' shadow map (SceneShaders.hpp): what throws a shadow, drawn from the sun into its
        // target. Before Draw() and before anything is drawn into the frame's own target; leaves the
        // screen bound. Nothing without the effects or where the device cannot.
        void RenderShadowMap(Render::Device& device, const SceneFrame& frame,
                             const WorldRenderAssets& assets);
        // Whether the terrain should be built with its ambient occlusion: the effects' terrain shader
        // compiles on this device (compiled here on first ask).
        [[nodiscard]] bool TerrainShadersReady() { return m_scene.Prepare(); }

        [[nodiscard]] const WorldRenderStatistics& Statistics() const noexcept { return m_statistics; }
        void ResetStatistics() noexcept { m_statistics = {}; }

    private:
        void DrawBackground(Render::Device& device, const SceneFrame& frame,
                            const WorldRenderAssets& assets);
        void DrawTerrainPass(Render::Device& device, const SceneFrame& frame,
                             const WorldRenderAssets& assets, const TerrainDrawnHook& terrainDrawn);
        void DrawCubes(Render::Device& device, const SceneFrame& frame,
                       const WorldRenderAssets& assets);
        void DrawModel(Render::Device& device, const SceneFrame& frame,
                       Render::Material& effect, const SceneModel& model);
        void DrawModelPart(Render::Device& device, Render::Paint& paint, const Assets::ModelPart& part, bool smoother);
        // Ultra's smoother model part (ModelSubdivision.hpp), made the first time it is asked for; nullptr
        // where it cannot be (the part is drawn as it is then).
        [[nodiscard]] const Render::Mesh* SmoothPart(const Assets::ModelPart& part);
        void DrawSelectionOverlay(Render::Device& device,
                                  Render::Material& effect, const SceneModel& model);
        void DrawDecals(Render::Device& device, const SceneFrame& frame,
                        const WorldRenderAssets& assets);
        void DrawBillboards(Render::Device& device, const SceneFrame& frame,
                            const WorldRenderAssets& assets);
        // The effects layer (SceneEffects, WorldEffects.cpp): fog on every world effect (or off again),
        // the shadows on the ground, the particles.
        void ApplyFog(Render::Device& device, const SceneFrame& frame,
                      const WorldRenderAssets& assets);
        void DrawShadows(Render::Device& device, const SceneFrame& frame);
        void DrawParticles(Render::Device& device, const SceneFrame& frame,
                           const WorldRenderAssets& assets);
        Render::Material* SheetMaterial(SceneSheet sheet, const WorldRenderAssets& assets) const;

        std::unique_ptr<Render::Mesh> m_backgroundMesh;
        std::unique_ptr<Render::Mesh> m_cubeMesh;
        std::vector<std::unique_ptr<Render::Mesh>> m_billboardMeshes; // one per batch
        std::unique_ptr<Render::Mesh> m_marineMesh;
        Render::Material m_decalMaterial;
        Render::Texture m_whiteTexture; // one pixel
        std::vector<Math::Mat4> m_bones;
        Render::Material m_shadowMaterial;
        Render::Texture m_shadowTexture;
        std::unique_ptr<Render::Mesh> m_shadowMesh;
        std::vector<std::unique_ptr<Render::Mesh>> m_particleMeshes;
        // Ultra: a batch's quads that shine (SceneQuad::glow) each drawn apart at its glow; this frame's.
        std::vector<std::unique_ptr<Render::Mesh>> m_glowMeshes;
        SurfaceShaders m_surfaces;
        SceneShaders m_scene;
        std::unordered_map<const Assets::ModelPart*, std::unique_ptr<const Render::Mesh>> m_smoothParts;
        unsigned m_shadowFrame = 0;
        bool m_sceneShading = false; // this frame's terrain drawn with m_scene (medium and high)
        bool m_modelShading = false; // ... and the models, cubes and grass (high)
        WorldRenderStatistics m_statistics;
        Render::Lines m_aidLines;
    };
}
