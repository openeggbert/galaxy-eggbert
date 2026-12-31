#include <GalaxyEggbert/Render/Texture.hpp>

#include <array>
#include <stdexcept>
#include <string>
#include <utility>

#if defined(__EMSCRIPTEN__)
#include <emscripten/html5_webgl.h>
#endif

namespace GalaxyEggbert::Render
{
    using namespace metagl;

    Texture::Texture(const Image& image) : Texture(std::span(&image, 1)) {}

    Texture::Texture(std::span<const Image> levels)
    {
        if (levels.empty() || levels.front().width <= 0 || levels.front().height <= 0)
        {
            throw std::invalid_argument("Texture: an empty picture");
        }
        width_ = levels.front().width;
        height_ = levels.front().height;
        levelCount_ = static_cast<int>(levels.size());
        if (KeepsSources())
        {
            source_.assign(levels.begin(), levels.end());
        }
        Create(levels);
    }

    Texture::Texture(int width, int height, Format format)
        : width_(width), height_(height), levelCount_(1), bottomUp_(true), format_(format)
    {
        Create({});
    }

    Texture::~Texture()
    {
        Destroy();
    }

    Texture::Texture(Texture&& other) noexcept : GpuResource(other)
    {
        *this = std::move(other);
    }

    Texture& Texture::operator=(Texture&& other) noexcept
    {
        if (this != &other)
        {
            Destroy();
            id_ = std::exchange(other.id_, {});
            width_ = std::exchange(other.width_, 0);
            height_ = std::exchange(other.height_, 0);
            levelCount_ = std::exchange(other.levelCount_, 0);
            bottomUp_ = std::exchange(other.bottomUp_, false);
            format_ = other.format_;
            source_ = std::exchange(other.source_, {});
        }
        return *this;
    }

    void Texture::Create(std::span<const Image> levels)
    {
        if (!CanUseGl())
        {
            return; // OnContextRestored() makes it
        }
        GLint previous = 0;
        glGetIntegerv(GetParameter::TextureBinding2D, &previous);
        glGenTextures(1, &id_);
        glBindTexture(TextureTarget::Texture2D, id_);
        if (levels.empty())
        {
            struct Storage
            {
                InternalFormat internal;
                PixelType type;
            };
            const Storage storage = format_ == Format::Rgba32F   ? Storage{InternalFormat::Rgba32F, PixelType::Float}
                                    : format_ == Format::Rgba16F ? Storage{InternalFormat::Rgba16F, PixelType::HalfFloat}
                                                                 : Storage{InternalFormat::Rgba8, PixelType::UnsignedByte};
            glTexImage2D(TextureTarget::Texture2D, 0, storage.internal, width_, height_, 0, PixelFormat::Rgba,
                         storage.type, nullptr);
        }
        for (std::size_t level = 0; level < levels.size(); ++level)
        {
            glTexImage2D(TextureTarget::Texture2D, static_cast<GLint>(level), InternalFormat::Rgba8, levels[level].width,
                         levels[level].height, 0, PixelFormat::Rgba, PixelType::UnsignedByte, levels[level].pixels.data());
        }
        // A texture counts as complete only up to this level; without it a filter that uses the smaller
        // versions would read black from a texture that has none.
        glTexParameteri(TextureTarget::Texture2D, TextureParameterSetter::MaxLevel, levelCount_ - 1);
        // Whatever a shader was given for this texture unit stays there.
        glBindTexture(TextureTarget::Texture2D, TextureId{static_cast<GLuint>(previous)});
    }

    void Texture::Destroy() noexcept
    {
        if (id_.value != 0 && CanUseGl())
        {
            glDeleteTextures(1, &id_);
        }
        id_ = {};
    }

    void Texture::OnContextLost()
    {
        id_ = {};
    }

    void Texture::OnContextRestored()
    {
        if (id_.value == 0 && !Empty() && (bottomUp_ || !source_.empty()))
        {
            Create(source_);
        }
    }

    namespace
    {
        [[nodiscard]] InternalFormat DepthStorage(DepthFormat format)
        {
            return format == DepthFormat::Depth24Stencil8 ? InternalFormat::Depth24Stencil8
                                                          : InternalFormat::DepthComponent24;
        }
    }

    RenderTarget::RenderTarget(int width, int height, ColorFormat color, DepthFormat depth)
        : color_(width, height,
                 color == ColorFormat::Rgba32F   ? Texture::Format::Rgba32F
                 : color == ColorFormat::Rgba16F ? Texture::Format::Rgba16F
                                                 : Texture::Format::Rgba8),
          depthFormat_(depth)
    {
        RenderTarget::OnContextRestored();
    }

    RenderTarget::~RenderTarget()
    {
        if (CanUseGl())
        {
            glDeleteFramebuffers(1, &framebuffer_);
            glDeleteRenderbuffers(1, &depth_);
        }
    }

    void RenderTarget::OnContextLost()
    {
        framebuffer_ = {};
        depth_ = {};
    }

    void RenderTarget::OnContextRestored()
    {
        if (!CanUseGl())
        {
            return;
        }
#if defined(__EMSCRIPTEN__)
        if (color_.format_ != Texture::Format::Rgba8)
        {
            // WebGL draws into numbers only when asked to. That is done when the page starts, but a context
            // that was lost and came back has forgotten it.
            emscripten_webgl_enable_extension(emscripten_webgl_get_current_context(), "EXT_color_buffer_float");
        }
#endif
        color_.OnContextRestored(); // whichever of the two is told first, the picture must exist here
        GLint previous = 0;
        glGetIntegerv(GetParameter::FramebufferBinding, &previous);
        glGenFramebuffers(1, &framebuffer_);
        glBindFramebuffer(FramebufferTarget::Framebuffer, framebuffer_);
        glFramebufferTexture2D(FramebufferTarget::Framebuffer, to_framebuffer_attachment(ColorAttachment::Color0),
                               TextureTarget::Texture2D, color_.Id(), 0);
        if (depthFormat_ != DepthFormat::None)
        {
            glGenRenderbuffers(1, &depth_);
            glBindRenderbuffer(RenderbufferTarget::Renderbuffer, depth_);
            glRenderbufferStorage(RenderbufferTarget::Renderbuffer, DepthStorage(depthFormat_), Width(), Height());
            glFramebufferRenderbuffer(FramebufferTarget::Framebuffer,
                                      depthFormat_ == DepthFormat::Depth24Stencil8 ? FramebufferAttachment::DepthStencil
                                                                                   : FramebufferAttachment::Depth,
                                      RenderbufferTarget::Renderbuffer, depth_);
        }
        const FramebufferStatus status = glCheckFramebufferStatus(FramebufferTarget::Framebuffer);
        glBindFramebuffer(FramebufferTarget::Framebuffer, FramebufferId{static_cast<GLuint>(previous)});
        if (status != FramebufferStatus::Complete)
        {
            glDeleteFramebuffers(1, &framebuffer_);
            glDeleteRenderbuffers(1, &depth_);
            framebuffer_ = {};
            depth_ = {};
            throw std::runtime_error("The graphics card cannot draw into a " + std::to_string(Width()) + "x" +
                                     std::to_string(Height()) + " picture of this format (framebuffer status " +
                                     std::to_string(static_cast<unsigned>(status)) + ")");
        }
    }
}
