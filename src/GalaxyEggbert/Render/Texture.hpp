#pragma once

#include <GalaxyEggbert/Render/GpuResource.hpp>
#include <GalaxyEggbert/Render/Image.hpp>

#include <span>
#include <vector>

namespace GalaxyEggbert::Render
{
    // A picture on the graphics card. Moved, never copied. An empty one (default constructed) has no
    // size and draws nothing.
    class Texture : private GpuResource
    {
    public:
        Texture() = default;
        explicit Texture(const Image& image);
        // The picture and its smaller versions, each half the size of the one before (mipmaps).
        explicit Texture(std::span<const Image> levels);
        ~Texture() override;
        Texture(Texture&& other) noexcept;
        Texture& operator=(Texture&& other) noexcept;

        [[nodiscard]] int Width() const noexcept { return width_; }
        [[nodiscard]] int Height() const noexcept { return height_; }
        [[nodiscard]] int LevelCount() const noexcept { return levelCount_; }
        [[nodiscard]] bool Empty() const noexcept { return width_ == 0; }

        // A render target's picture has its rows from the bottom, as OpenGL draws; a loaded one from
        // the top. Shaders that may read either turn the coordinate round (uRtFlipV).
        [[nodiscard]] bool BottomUp() const noexcept { return bottomUp_; }

        [[nodiscard]] metagl::TextureId Id() const noexcept { return id_; }

    private:
        friend class RenderTarget;
        enum class Format { Rgba8, Rgba16F, Rgba32F };
        // Storage without a picture, for a render target to draw into.
        Texture(int width, int height, Format format);

        void OnContextLost() override;
        void OnContextRestored() override;
        void Create(std::span<const Image> levels);
        void Destroy() noexcept;

        metagl::TextureId id_;
        int width_ = 0;
        int height_ = 0;
        int levelCount_ = 0;
        bool bottomUp_ = false;
        Format format_ = Format::Rgba8;
        std::vector<Image> source_; // kept only when GpuResource::KeepsSources()
    };

    enum class ColorFormat
    {
        Rgba8,   // 0 to 1 in 256 steps
        Rgba16F, // brighter than 1 and finer, for light before the exposure
        Rgba32F, // exact numbers, not colours
    };

    enum class DepthFormat
    {
        None,
        Depth24,
        Depth24Stencil8,
    };

    // A picture that is drawn into (Device::SetTarget) and read as a texture afterwards.
    class RenderTarget : private GpuResource
    {
    public:
        // Throws std::runtime_error when the graphics card cannot draw into this format.
        RenderTarget(int width, int height, ColorFormat color, DepthFormat depth);
        ~RenderTarget() override;
        RenderTarget(const RenderTarget&) = delete;
        RenderTarget& operator=(const RenderTarget&) = delete;

        [[nodiscard]] int Width() const noexcept { return color_.Width(); }
        [[nodiscard]] int Height() const noexcept { return color_.Height(); }
        [[nodiscard]] const Texture& Color() const noexcept { return color_; }
        [[nodiscard]] bool HasDepth() const noexcept { return depthFormat_ != DepthFormat::None; }

        [[nodiscard]] metagl::FramebufferId Id() const noexcept { return framebuffer_; }

    private:
        void OnContextLost() override;
        void OnContextRestored() override;

        Texture color_;
        DepthFormat depthFormat_;
        metagl::FramebufferId framebuffer_;
        metagl::RenderbufferId depth_;
    };
}
