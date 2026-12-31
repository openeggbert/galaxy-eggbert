#pragma once

// The 3D effects' Ultra finish (the Setup's "3D effects", Ultra): the world drawn in HDR at the
// window's own resolution, then put on the screen as a film camera would expose it.
//
//   the scene target   RGBA16F at the window's pixels, its depth too. What the world's
//                      shaders write is the display colour they always wrote, but no longer clipped at 1:
//                      lava, the lightning, the sun on water and the lights go above it.
//   auto exposure      the picture's mean log luminance, reduced on the GPU (64x64 .. 1x1), and an
//                      exposure that follows it over about a second (two 1x1 targets in turn)
//   HDR bloom          what is brighter than white once exposed, down a chain of halves and back up
//                      (each level's tent added to the one above): a wide soft glow, no hard cut-off
//   tonemapping        ACES (Stephen Hill's fit of the RRT and ODT): highlights roll off like film's
//   grading            a 32x32x32 colour table per world, built from its sky's colour (UltraLogic.hpp
//                      BuildGradeTable)
//   anti-aliasing      FXAA over the result (TAA replaces it where the frames' history allows)
//
// Not every graphics card blends between RGBA16F's texels: every pass fetches its texels itself
// (Bilinear() where it needs between them). Everything stays on the GPU; nothing is read
// back. Where a render target or a shader cannot be made, Begin() is false and the caller falls back.

#include <GalaxyEggbert/Game/SceneFrame.hpp>
#include <GalaxyEggbert/Game/UltraLogic.hpp>

#include <GalaxyEggbert/Math/Color.hpp>
#include <GalaxyEggbert/Math/Matrix.hpp>
#include <GalaxyEggbert/Math/Vector.hpp>
#include <GalaxyEggbert/Render/Device.hpp>
#include <GalaxyEggbert/Render/GpuResource.hpp>
#include <GalaxyEggbert/Render/Shader.hpp>
#include <GalaxyEggbert/Render/Texture.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>

namespace GalaxyEggbert::Game
{
    // The sun for Ultra's fog: its shadow map's two cascades (packed depth) and their light
    // view-projections (SceneShaders), and the way its light goes.
    struct UltraSun
    {
        const Render::Texture* shadowNear = nullptr;
        const Render::Texture* shadowFar = nullptr;
        Math::Mat4 nearViewProjection;
        Math::Mat4 farViewProjection;
        bool shadowed = false;
        Math::Vec3 direction{0.0f, -1.0f, 0.0f};
    };

    class UltraFinish : private Render::GpuResource
    {
    public:
        static constexpr int kGradeSize = kGradeTableSize;
        static constexpr int kBloomLevels = 6;

        // Draws what follows into the HDR scene target of `width` x `height` pixels (cleared to `clear`,
        // its depth too). False when the device cannot: nothing is bound then.
        bool Begin(Render::Device& device,
                   const Math::Color& clear, int width, int height);
        // The geometry pass (before Begin): binds its target (the same size), cleared; WorldRenderer::
        // DrawGeometry draws into it. EndGeometry() unbinds it and makes the screen's occlusion of it
        // (ambient occlusion r, the sun's contact shadow g; at the scene's size, for its shaders), which
        // it returns. Without a geometry pass this frame, no occlusion and no reflections.
        bool BeginGeometry(Render::Device& device, int width, int height);
        const Render::Texture* EndGeometry(Render::Device& device,
                                                                    const SceneFrame& frame,
                                                                    const Math::Vec3& sunDirection);
        // The frame's projection moved by a fraction of a pixel of a `width` x `height` target (the TAA's
        // samples, a new one each frame); `projection` kept as it was for the reprojection. Before the
        // frame is drawn, on every Ultra frame.
        [[nodiscard]] Math::Mat4 Jitter(const Math::Mat4& projection, int width,
                                                               int height);
        // Reflects (the water: screen-space reflections), exposes, glows, tonemaps and grades the scene
        // onto the screen (the picture's 800x480).
        void End(Render::Device& device, const SceneFrame& frame,
                 const UltraSun& sun = {});

        [[nodiscard]] int Width() const noexcept { return m_width; }
        [[nodiscard]] int Height() const noexcept { return m_height; }

    private:
        // Its targets make themselves again, but empty: nothing of an earlier frame is in them.
        void OnContextLost() override {}
        void OnContextRestored() override
        {
            m_exposureFresh = true;
            m_historyValid = false;
        }

        bool Prepare(int width, int height);
        void Pass(Render::Device& device, const Render::RenderTarget& target, const Render::RenderTarget& source,
                  Render::Shader& shader, bool add = false);
        void Exposure(Render::Device& device);
        void SetCamera(Render::Shader& shader, const SceneFrame& frame) const;
        void Bloom(Render::Device& device);
        void UpdateGrade(const Math::Vec3& sky);

        bool m_failed = false;
        int m_width = 0;
        int m_height = 0;
        int m_exposureIndex = 0;   // which of the two 1x1 targets holds this frame's exposure
        bool m_exposureFresh = true; // the first frame takes the picture's exposure at once
        bool m_geometryValid = false; // this frame's geometry drawn
        bool m_historyValid = false;  // the TAA's last result is of the last frame
        bool m_previousValid = false;
        int m_historyIndex = 0;
        Math::Mat4 m_projection;             // this frame's, before its jitter
        Math::Mat4 m_previousViewProjection; // the last frame's
        std::chrono::steady_clock::time_point m_previousTime;
        unsigned m_frame = 0;
        Math::Vec3 m_gradeSky;

        using Target = std::unique_ptr<Render::RenderTarget>;
        using Shader = std::unique_ptr<Render::Shader>;
        Target m_scene;
        std::array<Target, 4> m_luminance;     // 64, 16, 4, 1
        std::array<Target, 2> m_exposure;      // 1x1 each, in turn
        std::array<Target, kBloomLevels> m_bloom; // halves of the scene
        Target m_graded;                       // tonemapped, before the anti-aliasing
        Target m_geometry;                     // normal (octahedral), depth, mirror; its depth buffer
        Target m_occlusionRaw;
        Target m_occlusionSmooth;              // the shaders' screen occlusion
        Target m_occlusionAcross;              // its blur's first pass
        Target m_reflection;                   // the reflections: colour, weight
        Target m_fog;                          // the air, half the size: light scattered in, what is left
        std::array<Target, 2> m_history;       // the TAA's results, in turn
        Render::Texture m_grade;
        Shader m_logLuminance;
        Shader m_reduce;
        Shader m_adapt;
        Shader m_bloomPrefilter;
        Shader m_bloomDown;
        Shader m_bloomUp;
        Shader m_tonemap;
        Shader m_fxaa;
        Shader m_occlusion;
        Shader m_occlusionBlur;
        Shader m_reflections;
        Shader m_fogPass;
        Shader m_temporal;
        Shader m_lens;
    };
}
