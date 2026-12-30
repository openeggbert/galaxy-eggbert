#pragma once

// The 3D effects' lighting (the Setup's "3D effects"): the terrain and the models drawn with GLSL of their
// own instead of the standard Material, so that
//  - the terrain's corners are shaded by how shut in they are (ambient occlusion, baked by TerrainRenderer),
//  - everything solid throws a real shadow from the sun (a shadow map: the world seen from the sun, its
//    depth kept in a render target, looked up by the terrain and the models),
//  - lava, explosions, the lightning and the electrodes light what is near them (point lights).
// The terrain is lit as its Material lights it (TerrainLighting.hpp), the models as their own Material
// is set up (its lights read from it), so the classic look stays where no effect falls.
//
// Where the shaders do not compile, Ready() is false and the Materials draw as without the effects (the fog, the soft round shadows and the particles remain).
//
// Ultra (SceneEffects::ultra) draws the terrain and the models with programs of their own, compiled
// apart (the other levels' programs are untouched): physically based light in linear light, the sky's
// light from the world's background picture, the atlas's surface maps, the screen's occlusion
// (UltraAssets.hpp). Where they do not compile, Ultra's world is lit as High's.

#include <GalaxyEggbert/Game/SceneFrame.hpp>
#include <GalaxyEggbert/Game/UltraAssets.hpp>
#include <GalaxyEggbert/Game/UltraLogic.hpp>

#include <GalaxyEggbert/Math/Matrix.hpp>
#include <GalaxyEggbert/Math/Vector.hpp>
#include <GalaxyEggbert/Render/Device.hpp>
#include <GalaxyEggbert/Render/Material.hpp>
#include <GalaxyEggbert/Render/Shader.hpp>
#include <GalaxyEggbert/Render/Texture.hpp>

#include <array>
#include <memory>
#include <vector>

namespace GalaxyEggbert::Game
{
    class SceneShaders
    {
    public:
        static constexpr int kMaxBones = 56;     // the real Blupi's skeleton; WebGL 2's uniform floor
        static constexpr int kMaxLights = 8;
        static constexpr int kShadowSize = 1024; // texels a side, each cascade
        static constexpr std::size_t kCascades = 2;
        static constexpr float kNearSpan = 44.0f; // blocks across: a 23rd of a block a texel
        static constexpr float kFarSpan = 160.0f;

        // Compiles everything on first use; false when the device cannot (never tried again).
        bool Prepare();
        [[nodiscard]] bool Ready() const noexcept { return m_ready; }

        // --- The shadow map: the casters drawn from the sun ---------------------------------------
        // Binds cascade `cascade`'s target (0 near, 1 far), its camera from the sun. Draw the casters
        // into each in turn; EndShadowPass() unbinds the last (back to the screen) and lets go of it.
        void BeginShadowPass(Render::Device& device, const SceneFrame& frame,
                             int cascade);
        void EndShadowPass(Render::Device& device);
        [[nodiscard]] bool Casting() const noexcept { return m_casting; }
        // The cascade's span (blocks across) and the way the sunlight goes.
        [[nodiscard]] float CascadeSpan(int cascade) const noexcept { return m_cascadeSpan[static_cast<std::size_t>(cascade)]; }
        [[nodiscard]] static Math::Vec3 SunDirection();
        [[nodiscard]] Render::Shader& DepthSolid() { return *m_depthSolid; }
        [[nodiscard]] Render::Shader& DepthCutout() { return *m_depthCutout; }
        // The skinned casters' shader set to these bones and world; nullptr when the skeleton is too big.
        [[nodiscard]] Render::Shader* SkinnedCaster(
            const std::vector<Math::Mat4>& bones, const Math::Mat4& world);
        [[nodiscard]] bool ShadowMapped() const noexcept { return m_shadowValid; }
        // The cascades' maps (packed depth) and their light view-projections, for Ultra's fog (UltraFinish).
        [[nodiscard]] const Render::RenderTarget* ShadowMap(std::size_t cascade) const
        {
            return cascade < kCascades ? m_shadowMaps[cascade].get() : nullptr;
        }
        [[nodiscard]] const Math::Mat4& LightViewProjection(std::size_t cascade) const
        {
            return m_lightViewProjection[cascade < kCascades ? cascade : 0];
        }
        void DropShadowMap() noexcept { m_shadowValid = m_farReady = false; }

        // --- The main pass ----------------------------------------------------------------------------
        // The frame's camera, fog, lights and shadow for every shader; the terrain's texture and camera.
        // `ultra` (Ultra's lending, nullptr otherwise) switches the terrain's and the models' programs to
        // Ultra's for this frame.
        void SetFrame(Render::Device& device, const SceneFrame& frame,
                      const Render::Material& terrain,
                      const UltraSceneAssets* ultra = nullptr);
        [[nodiscard]] bool UltraActive() const noexcept { return m_ultraActive; }
        [[nodiscard]] Render::Shader* Occluded() const
        {
            return m_ultraActive ? m_ultraOccluded.get() : m_occluded.get();
        }
        [[nodiscard]] Render::Shader* Lit() const
        {
            return m_ultraActive ? m_ultraLit.get() : m_lit.get();
        }
        [[nodiscard]] Render::Shader* Cutout() const { return m_cutout.get(); }
        // A lit (position, normal, uv) mesh with its own texture and world (the cubes, the grass).
        Render::Shader& LitWith(Render::Device& device, const Render::Texture* texture, const Math::Mat4& world);
        // The models: their Material's lights and colours, these bones, world, alpha and tint.
        bool PrepareModel(Render::Material& stock,
                          const std::vector<Math::Mat4>& bones,
                          const Math::Mat4& world, float alpha, bool tinted,
                          const Math::Vec3& tint);
        [[nodiscard]] Render::Shader& Model()
        {
            return m_ultraActive ? *m_ultraModel : *m_model;
        }
        // The part about to be drawn with Model(): its Ray Dream material (nullptr: its texture as it is).
        void SetPartMaterial(const ProceduralMaterial* material);
        // The billboards (position, uv) on this sheet's texture, at this alpha, darkened in the sun's shadow;
        // at Ultra lit as the rest, or shining `glow` times above white (SceneQuad::glow).
        // `gi`: the light from around at them (SceneQuad::gi).
        Render::Shader& SpriteWith(
            Render::Device& device, const Render::Texture* texture, float alpha, float glow = 1.0f,
            const Math::Vec3& gi = Math::Vec3(1.0f, 1.0f, 1.0f));
        // Ultra: the relief about to be drawn with Lit(), its chunk's light from around and its lowest
        // corner (TerrainShading::reliefGi); nullptr: the reliefs done, the baked colour's light again.
        void SetReliefGi(Render::Device& device, const Render::Texture* table, const Math::Vec3& boxMin);
        [[nodiscard]] bool UltraParticles() const noexcept { return m_ultraActive && m_ultraParticle != nullptr; }
        // Ultra's particles (position, colour, uv) on this sheet's texture, lit or shining as SpriteWith();
        // nullptr where Ultra is not drawing (a Material draws them).
        // `gi` the light from around at them; `colorIsGi`: the vertex colour is each one's, halved (the
        // billboards), not a tint.
        [[nodiscard]] Render::Shader* UltraParticleWith(
            Render::Device& device, const Render::Texture* texture, float glow,
            const Math::Vec3& gi = Math::Vec3(1.0f, 1.0f, 1.0f),
            bool colorIsGi = false, float alpha = 1.0f);

        // --- Ultra's geometry pass (UltraFinish.hpp) -------------------------------------------------
        // The frame's camera on the geometry pass's programs; false where Ultra's programs do not compile.
        bool BeginGeometry(const SceneFrame& frame);
        // Compiles Ultra's programs on first use; false where they do not compile (never tried again).
        bool PrepareUltra();
        [[nodiscard]] Render::Shader& GeometrySolid() { return *m_geometrySolid; }
        // The water's surface (its waves' normals); the solid program where it does not compile.
        [[nodiscard]] Render::Shader& GeometryWater()
        {
            return m_geometryWater ? *m_geometryWater : *m_geometrySolid;
        }
        [[nodiscard]] Render::Shader& GeometryCutout() { return *m_geometryCutout; }
        // The terrain's (its surface map: a mirror where it is smooth or metal), for its meshes with the
        // baked colour (Occluded) and without (Lit); the surface map bound on unit 4 by the caller.
        [[nodiscard]] Render::Shader& GeometryOccluded() { return *m_geometryOccluded; }
        [[nodiscard]] Render::Shader& GeometryLit() { return *m_geometryLit; }
        [[nodiscard]] Render::Shader* SkinnedGeometry(
            const std::vector<Math::Mat4>& bones, const Math::Mat4& world);

    private:
        void SetCommon(Render::Device& device, Render::Shader& shader);
        void SetUltra(Render::Device& device, const UltraSceneAssets& ultra);
        static void SetBones(Render::Shader& shader,
                             const std::vector<Math::Mat4>& bones);

        bool m_tried = false;
        bool m_ready = false;
        bool m_shadowValid = false;
        int m_shadowSize = 2048;
        float m_debug = 0.0f;
        bool m_casting = false;
        bool m_farReady = false; // the far cascade drawn since the shadow map was last dropped
        std::array<Math::Mat4, kCascades> m_lightViewProjection{};
        std::array<float, kCascades> m_cascadeSpan{};
        const SceneFrame* m_frame = nullptr;
        std::array<std::unique_ptr<Render::RenderTarget>, kCascades> m_shadowMaps;
        std::unique_ptr<Render::Shader> m_depthSolid;
        std::unique_ptr<Render::Shader> m_depthCutout;
        std::unique_ptr<Render::Shader> m_depthSkinned;
        std::unique_ptr<Render::Shader> m_occluded;
        std::unique_ptr<Render::Shader> m_lit;
        std::unique_ptr<Render::Shader> m_cutout;
        std::unique_ptr<Render::Shader> m_model;
        std::unique_ptr<Render::Shader> m_sprite;
        // Ultra's programs, compiled on its first frame.
        bool m_ultraTried = false;
        bool m_ultraReady = false;
        bool m_ultraActive = false;
        std::unique_ptr<Render::Shader> m_ultraOccluded;
        std::unique_ptr<Render::Shader> m_ultraLit;
        std::unique_ptr<Render::Shader> m_ultraModel;
        std::unique_ptr<Render::Shader> m_geometrySolid;
        std::unique_ptr<Render::Shader> m_geometryCutout;
        std::unique_ptr<Render::Shader> m_geometrySkinned;
        std::unique_ptr<Render::Shader> m_geometryOccluded;
        std::unique_ptr<Render::Shader> m_geometryLit;
        std::unique_ptr<Render::Shader> m_geometryWater; // nullptr: not compiled
        std::unique_ptr<Render::Shader> m_ultraSprite;   // nullptr: not compiled
        std::unique_ptr<Render::Shader> m_ultraParticle; // nullptr: not compiled
        Render::Shader* UltraSprite(Render::Device& device, Render::Shader* shader, const Render::Texture* texture,
                                    float glow);
        Render::Texture m_white; // 1x1, for what is missing
        UltraSurface m_modelSurface; // the model being drawn's own (its specular power)
        bool m_ultraScreenOcclusion = false;
    };
}
