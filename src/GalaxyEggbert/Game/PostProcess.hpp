#pragma once

// The 3D effects' finish (the Setup's "3D effects"): the world is drawn into a render target, then put on
// the screen with what shines glowing (bloom: the bright parts, blurred, laid over the picture -- lava,
// the lightning, explosions, the sun on water) and a light grade (a touch more colour, the corners a
// little darker), then smoothed (FXAA: the stair-steps along the blocks' edges blended away). The HUD is
// drawn after it, untouched.
//
// Where a render target or a shader cannot be made, Begin() is false and the world is drawn straight to the screen as without the effects.

#include <GalaxyEggbert/Math/Color.hpp>
#include <GalaxyEggbert/Render/Device.hpp>
#include <GalaxyEggbert/Render/Shader.hpp>
#include <GalaxyEggbert/Render/Texture.hpp>

#include <memory>

namespace GalaxyEggbert::Game
{
    // The full-screen passes' vertex shader (Render::DrawScreenPass: TexCoord across the source) and
    // the FXAA fragment shader, shared with the Ultra finish (UltraFinish.hpp).
    [[nodiscard]] const char* PostVertexSource() noexcept;
    [[nodiscard]] const char* FxaaFragmentSource() noexcept;

    class PostProcess
    {
    public:
        // Draws what follows into the scene target (cleared to `clear`, its depth too). False when the
        // device cannot: then nothing is bound and the caller draws to the screen.
        // `width` x `height` (when given) is the target's size in pixels where it differs from the
        // picture's 800x480 (Ultra: the window's own pixels).
        bool Begin(Render::Device& device,
                   const Math::Color& clear, int width = 0, int height = 0);
        // Back to the screen: the scene smoothed (FXAA), with its glow and grade when `glow`.
        void End(Render::Device& device, bool glow = true);

    private:
        bool Prepare(int width, int height);

        bool m_failed = false;
        int m_width = 0;       // the targets'
        int m_height = 0;
        std::unique_ptr<Render::RenderTarget> m_scene;
        std::unique_ptr<Render::RenderTarget> m_bright;
        std::unique_ptr<Render::RenderTarget> m_blur;
        std::unique_ptr<Render::RenderTarget> m_graded; // before the smoothing
        std::unique_ptr<Render::Shader> m_brightPass;
        std::unique_ptr<Render::Shader> m_blurPass;
        std::unique_ptr<Render::Shader> m_composite;
        std::unique_ptr<Render::Shader> m_fxaa;
    };
}
