#pragma once

// The 3D effects' shaders (the Setup's "3D effects"): the water's moving surface and the lava's glow,
// drawn on the terrain's own water and lava meshes in place of its Material. Lit and fogged as the
// Material lights the terrain (TerrainLighting.hpp), so the rest of the world matches.
//
// Where a shader does not compile, Water() or Lava() is nullptr and the terrain keeps its Material.

#include <GalaxyEggbert/Game/SceneFrame.hpp>
#include <GalaxyEggbert/Game/UltraAssets.hpp>

#include <GalaxyEggbert/Render/Device.hpp>
#include <GalaxyEggbert/Render/Material.hpp>
#include <GalaxyEggbert/Render/Shader.hpp>

#include <memory>

namespace GalaxyEggbert::Game
{
    class SurfaceShaders
    {
    public:
        // Compiles both on first use; false when the device cannot (they are then never tried again).
        bool Prepare();
        // Takes the terrain material's camera and texture and the frame's fog and clock; `ultra` (Ultra's
        // lending, nullptr otherwise) switches both to Ultra's programs for this frame.
        void Update(Render::Device& device,
                    const Render::Material& terrain, const SceneFrame& frame,
                    const UltraSceneAssets* ultra = nullptr);

        // Binds their textures again. A shader's texture is bound when it is set, not when it draws:
        // the water draws last of all (after the models, each binding its own), so it sampled whatever
        // texture came last -- the water's colour changed with the view, opaque (reported).
        void BindTextures(Render::Device& device, const Render::Material& terrain,
                          const UltraSceneAssets* ultra = nullptr);

        [[nodiscard]] Render::Shader* Water() const noexcept
        {
            return m_ultraActive ? m_ultraWater.get() : m_water.get();
        }
        [[nodiscard]] Render::Shader* Lava() const noexcept
        {
            return m_ultraActive ? m_ultraLava.get() : m_lava.get();
        }

    private:
        void SetCommon(Render::Device& device, Render::Shader& shader, const Render::Material& terrain,
                       const SceneFrame& frame);

        bool m_tried = false;
        std::unique_ptr<Render::Shader> m_water;
        std::unique_ptr<Render::Shader> m_lava;
        bool m_ultraTried = false;
        bool m_ultraActive = false;
        std::unique_ptr<Render::Shader> m_ultraWater;
        std::unique_ptr<Render::Shader> m_ultraLava;
    };
}
