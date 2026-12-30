#pragma once

#include <GalaxyEggbert/Math/Color.hpp>
#include <GalaxyEggbert/Math/Rect.hpp>
#include <GalaxyEggbert/Render/GpuResource.hpp>
#include <GalaxyEggbert/Render/Image.hpp>
#include <GalaxyEggbert/Render/ScreenLayout.hpp>
#include <GalaxyEggbert/Render/Texture.hpp>

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>

namespace GalaxyEggbert::Render
{
    class Program;

    // How a drawn colour joins the one already there. `a` is the drawn alpha.
    enum class Blend : std::uint8_t
    {
        Opaque,        // replaces it
        Alpha,         // drawn * a + there * (1 - a): ordinary pictures
        Premultiplied, // drawn + there * (1 - a): colours already multiplied by their alpha
        Additive,      // drawn * a + there: light
        Multiply,      // drawn * there, the alpha kept: a tint over everything
    };

    enum class Depth : std::uint8_t
    {
        Off,
        ReadWrite, // hidden by what is nearer, and hides what is behind
        ReadOnly,  // hidden by what is nearer, hides nothing: see-through things
    };

    // The triangles not drawn. A front face's corners run clockwise on the screen.
    enum class Cull : std::uint8_t
    {
        None,
        BackFaces,
        FrontFaces,
    };

    // How a texture is read between and beyond its pixels.
    enum class Sampler : std::uint8_t
    {
        PointClamp,  // the nearest pixel; the edge goes on outside
        LinearClamp, // the four around, mixed; the edge goes on outside
        LinearWrap,  // the same, but the picture repeats
        LinearSky,   // repeats across, the edge goes on up and down: a panorama
    };

    // Moves what is drawn nearer in depth only (negative values), for one surface lying on another.
    struct DepthBias
    {
        float constant = 0.0f; // in depth, 0 to 1
        float slope = 0.0f;    // times the triangle's steepness

        friend bool operator==(const DepthBias&, const DepthBias&) = default;
    };

    // Everything the next draw obeys besides its mesh and its paint. Plain values: save a copy to put
    // it back later.
    struct DrawState
    {
        static constexpr std::size_t kTextureUnits = 8;

        Blend blend = Blend::Opaque;
        Depth depth = Depth::ReadWrite;
        Cull cull = Cull::BackFaces;
        DepthBias depthBias;
        std::array<Sampler, kTextureUnits> samplers = AllSamplers(Sampler::LinearWrap);

        [[nodiscard]] static constexpr std::array<Sampler, kTextureUnits> AllSamplers(Sampler sampler)
        {
            std::array<Sampler, kTextureUnits> all{};
            all.fill(sampler);
            return all;
        }
    };

    // The graphics card: where the game draws, and how. The window (Platform/Window.hpp) makes the
    // OpenGL context and swaps its pictures; everything between goes through here. One thread only.
    class Device : private GpuResource
    {
    public:
        // The context must be current and MetaGL initialized. The size is the window's, in pixels.
        Device(int windowWidth, int windowHeight);
        ~Device() override;
        Device(const Device&) = delete;
        Device& operator=(const Device&) = delete;

        // Free to change at any time; the next draw uses it.
        DrawState state;

        // The window's size in pixels.
        [[nodiscard]] int WindowWidth() const noexcept { return windowWidth_; }
        [[nodiscard]] int WindowHeight() const noexcept { return windowHeight_; }
        void ResizeWindow(int width, int height);
        // Copies the finished picture into the window; the window then shows it.
        void Present();

        // Draws into the target from now on, or into the player's picture (nullptr). What it held stays:
        // Clear() it when not drawing all over it.
        //
        // The player's picture is always 800x480 to the game (ScreenLayout.hpp), but it is drawn with
        // as many pixels as the window has for it. It is a target of its own, not the window itself, so
        // that it can be read back and shown again.
        void SetTarget(const RenderTarget* target);
        // Fills the whole target, the stripes beside the player's picture too, and clears its depth.
        void Clear(const Math::Color& color);

        // The size of what is drawn into, as the game lays it out: 800x480 for the player's picture.
        [[nodiscard]] int Width() const noexcept { return target_ != nullptr ? target_->Width() : kScreenWidth; }
        [[nodiscard]] int Height() const noexcept { return target_ != nullptr ? target_->Height() : kScreenHeight; }

        // The player's picture as drawn so far, 800x480 whatever the window's size, alpha as drawn too.
        // Slow: it waits for the card.
        [[nodiscard]] Image ReadPicture() const;
        [[nodiscard]] Math::Color ReadPixel(int x, int y) const;

        void BindTexture(int unit, const Texture& texture);
        // False while the card is lost; nothing is drawn then.
        [[nodiscard]] bool CanDraw() const noexcept { return CanUseGl(); }
        // Makes `state` hold on the card. Mesh and Lines call it before they draw.
        void ApplyState();

        // XNA 4.0, for which the game was first written, had its pixel centres half a pixel elsewhere
        // than OpenGL has. What is drawn with a Material keeps to them; this is how far to move it, in
        // the -1 to 1 the card counts in.
        [[nodiscard]] Math::Vec2 PixelCenterOffset(bool lines) const noexcept;

        // The compiled shader of one kind of Material (Material.cpp), made when first used.
        [[nodiscard]] Program& MaterialProgram(unsigned features);

    private:
        void OnContextLost() override;
        void OnContextRestored() override;
        void CreateSamplers();
        void MakePicture();
        // Of a pixel of the 800x480 picture: its pixel in picture_, rows from the bottom as OpenGL has them.
        struct WindowPixel
        {
            int x;
            int y;
        };
        [[nodiscard]] WindowPixel PixelOfPicture(int x, int y) const noexcept;

        int windowWidth_;
        int windowHeight_;
        std::unique_ptr<RenderTarget> picture_; // as large as the window
        const RenderTarget* target_ = nullptr;  // nullptr: picture_
        Math::Rect viewport_;                   // the pixels of the target that are drawn into
        float pixelCenter_ = 0.0f;
        std::array<metagl::SamplerId, 4> samplers_{}; // by Sampler
        std::map<unsigned, std::unique_ptr<Program>> materialPrograms_;

        // What the card holds now; empty when unknown.
        std::optional<Blend> blend_;
        std::optional<Depth> depth_;
        std::optional<Cull> cull_;
        std::optional<DepthBias> bias_;
        std::array<std::optional<Sampler>, DrawState::kTextureUnits> boundSamplers_{};
    };
}
