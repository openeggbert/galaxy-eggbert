#include <GalaxyEggbert/Render/Device.hpp>

#include <GalaxyEggbert/Render/Shader.hpp>

#include <algorithm>
#include <cmath>

namespace GalaxyEggbert::Render
{
    using namespace metagl;

    namespace
    {
        void Switch(Capability capability, bool on)
        {
            if (on)
            {
                glEnable(capability);
            }
            else
            {
                glDisable(capability);
            }
        }

        void ApplyBlend(Blend blend)
        {
            Switch(Capability::Blend, blend != Blend::Opaque);
            switch (blend)
            {
                case Blend::Opaque: break;
                case Blend::Alpha: glBlendFunc(BlendFactor::SrcAlpha, BlendFactor::OneMinusSrcAlpha); break;
                case Blend::Premultiplied: glBlendFunc(BlendFactor::One, BlendFactor::OneMinusSrcAlpha); break;
                case Blend::Additive: glBlendFunc(BlendFactor::SrcAlpha, BlendFactor::One); break;
                case Blend::Multiply:
                    glBlendFuncSeparate(BlendFactor::DstColor, BlendFactor::Zero, BlendFactor::Zero, BlendFactor::One);
                    break;
            }
        }

        void ApplyDepth(Depth depth)
        {
            Switch(Capability::DepthTest, depth != Depth::Off);
            glDepthMask(depth == Depth::ReadWrite ? GL_TRUE : GL_FALSE);
        }

        void ApplyCull(Cull cull)
        {
            // OpenGL's own front faces run counter-clockwise: its front is this game's back.
            Switch(Capability::CullFace, cull != Cull::None);
            if (cull != Cull::None)
            {
                glCullFace(cull == Cull::BackFaces ? CullFace::Front : CullFace::Back);
            }
        }

        void ApplyBias(const DepthBias& bias)
        {
            // Every depth buffer here has 24 bits; OpenGL counts in its smallest steps.
            constexpr float kDepthSteps = 16777215.0f;
            Switch(Capability::PolygonOffsetFill, bias != DepthBias{});
            glPolygonOffset(bias.slope, bias.constant * kDepthSteps);
        }
    }

    Device::Device(int windowWidth, int windowHeight)
        : windowWidth_(std::max(windowWidth, 1)), windowHeight_(std::max(windowHeight, 1))
    {
        Device::OnContextRestored();
    }

    Device::~Device()
    {
        if (CanUseGl())
        {
            glDeleteSamplers(static_cast<GLsizei>(samplers_.size()), samplers_.data());
        }
    }

    void Device::OnContextLost()
    {
        samplers_ = {};
        blend_.reset();
        depth_.reset();
        cull_.reset();
        bias_.reset();
        boundSamplers_ = {};
    }

    void Device::OnContextRestored()
    {
        if (!CanUseGl())
        {
            return;
        }
        OnContextLost(); // nothing is known about a new context
        glDisable(Capability::ScissorTest);
        glDepthFunc(CompareFunc::Lequal);
        glDepthRangef(0.0f, 1.0f);
        glClearDepthf(1.0f);
        CreateSamplers();

        // Just under half a pixel, or a corner in the very middle of a pixel would fall out: 63/64 of
        // it, less where the card places corners more roughly.
        GLint subpixelBits = 0;
        glGetIntegerv(GetParameter::SubpixelBits, &subpixelBits);
        pixelCenter_ = 63.0f / 64.0f;
        if (subpixelBits > 1 && subpixelBits < 24)
        {
            pixelCenter_ = std::min(pixelCenter_, 1.0f - std::ldexp(1.0f, 1 - subpixelBits));
        }

        MakePicture();
        SetTarget(nullptr);
    }

    void Device::MakePicture()
    {
        picture_ = std::make_unique<RenderTarget>(windowWidth_, windowHeight_, ColorFormat::Rgba8,
                                                  DepthFormat::Depth24);
    }

    void Device::CreateSamplers()
    {
        struct Mode
        {
            bool smooth;
            TextureWrapMode across;
            TextureWrapMode down;
        };
        // By Sampler. "Mipmap" filters also read the smaller versions of a texture that has them.
        constexpr std::array<Mode, 4> kModes = {{
            {false, TextureWrapMode::ClampToEdge, TextureWrapMode::ClampToEdge},
            {true, TextureWrapMode::ClampToEdge, TextureWrapMode::ClampToEdge},
            {true, TextureWrapMode::Repeat, TextureWrapMode::Repeat},
            {true, TextureWrapMode::Repeat, TextureWrapMode::ClampToEdge},
        }};
        glGenSamplers(static_cast<GLsizei>(samplers_.size()), samplers_.data());
        for (std::size_t i = 0; i < samplers_.size(); ++i)
        {
            const Mode& mode = kModes[i];
            const auto set = [&](SamplerParameter parameter, auto value)
            { glSamplerParameteri(samplers_[i], parameter, static_cast<GLint>(value)); };
            set(SamplerParameter::MinFilter,
                mode.smooth ? TextureMinFilter::LinearMipmapLinear : TextureMinFilter::NearestMipmapNearest);
            set(SamplerParameter::MagFilter, mode.smooth ? TextureMagFilter::Linear : TextureMagFilter::Nearest);
            set(SamplerParameter::WrapS, mode.across);
            set(SamplerParameter::WrapT, mode.down);
        }
    }

    void Device::ResizeWindow(int width, int height)
    {
        width = std::max(width, 1);
        height = std::max(height, 1);
        if (width == windowWidth_ && height == windowHeight_)
        {
            return;
        }
        windowWidth_ = width;
        windowHeight_ = height;
        if (!CanUseGl())
        {
            return; // OnContextRestored() makes the picture
        }
        MakePicture();
        if (target_ == nullptr)
        {
            SetTarget(nullptr);
        }
    }

    void Device::Present()
    {
        if (!CanUseGl())
        {
            return;
        }
        glBindFramebuffer(FramebufferTarget::ReadFramebuffer, picture_->Id());
        glBindFramebuffer(FramebufferTarget::DrawFramebuffer, FramebufferId{0});
        glBlitFramebuffer(0, 0, windowWidth_, windowHeight_, 0, 0, windowWidth_, windowHeight_,
                          ClearBufferBit::Color, BlitFilter::Nearest);
        SetTarget(nullptr);
    }

    void Device::SetTarget(const RenderTarget* target)
    {
        target_ = target;
        viewport_ = target != nullptr ? Math::Rect{0, 0, target->Width(), target->Height()}
                                      : ScreenArea(windowWidth_, windowHeight_);
        if (CanUseGl())
        {
            const RenderTarget& now = target != nullptr ? *target : *picture_;
            glBindFramebuffer(FramebufferTarget::Framebuffer, now.Id());
            // OpenGL counts rows from the bottom.
            glViewport(viewport_.x, now.Height() - viewport_.Bottom(), viewport_.width, viewport_.height);
        }
    }

    void Device::Clear(const Math::Color& color)
    {
        if (!CanUseGl())
        {
            return;
        }
        const Math::Vec4 c = color.ToVec4();
        glClearColor(c.x, c.y, c.z, c.w);
        glDepthMask(GL_TRUE); // or the depth would not be cleared
        depth_.reset();
        glClear(ClearBufferBit::Color | ClearBufferBit::Depth);
    }

    Image Device::ReadPicture() const
    {
        Image picture(kScreenWidth, kScreenHeight);
        if (!CanUseGl())
        {
            return picture;
        }
        Image window(windowWidth_, windowHeight_); // its lowest row first
        glBindFramebuffer(FramebufferTarget::ReadFramebuffer, picture_->Id());
        glReadPixels(0, 0, windowWidth_, windowHeight_, PixelFormat::Rgba, PixelType::UnsignedByte,
                     window.pixels.data());
        glBindFramebuffer(FramebufferTarget::ReadFramebuffer, target_ != nullptr ? target_->Id() : picture_->Id());
        for (int y = 0; y < kScreenHeight; ++y)
        {
            for (int x = 0; x < kScreenWidth; ++x)
            {
                const WindowPixel at = PixelOfPicture(x, y);
                picture.At(x, y) = window.At(at.x, at.y);
            }
        }
        return picture;
    }

    Math::Color Device::ReadPixel(int x, int y) const
    {
        Math::Color color;
        if (CanUseGl())
        {
            const WindowPixel at = PixelOfPicture(x, y);
            glBindFramebuffer(FramebufferTarget::ReadFramebuffer, picture_->Id());
            glReadPixels(at.x, at.y, 1, 1, PixelFormat::Rgba, PixelType::UnsignedByte, &color);
            glBindFramebuffer(FramebufferTarget::ReadFramebuffer, target_ != nullptr ? target_->Id() : picture_->Id());
        }
        return color;
    }

    Device::WindowPixel Device::PixelOfPicture(int x, int y) const noexcept
    {
        // The window's pixel in the middle of the picture's.
        const Math::Rect area = ScreenArea(windowWidth_, windowHeight_);
        const int column = area.x + static_cast<int>((x + 0.5) * area.width / kScreenWidth);
        const int row = area.y + static_cast<int>((y + 0.5) * area.height / kScreenHeight);
        return {std::clamp(column, 0, windowWidth_ - 1), windowHeight_ - 1 - std::clamp(row, 0, windowHeight_ - 1)};
    }

    void Device::BindTexture(int unit, const Texture& texture)
    {
        if (!CanUseGl())
        {
            return;
        }
        glActiveTexture(static_cast<TextureUnit>(static_cast<GLenum>(TextureUnit::Texture0) + static_cast<GLenum>(unit)));
        glBindTexture(TextureTarget::Texture2D, texture.Id());
    }

    void Device::ApplyState()
    {
        if (blend_ != state.blend)
        {
            ApplyBlend(state.blend);
            blend_ = state.blend;
        }
        // A target without a depth buffer cannot test it.
        const Depth depth = target_ != nullptr && !target_->HasDepth() ? Depth::Off : state.depth;
        if (depth_ != depth)
        {
            ApplyDepth(depth);
            depth_ = depth;
        }
        if (cull_ != state.cull)
        {
            ApplyCull(state.cull);
            cull_ = state.cull;
        }
        if (bias_ != state.depthBias)
        {
            ApplyBias(state.depthBias);
            bias_ = state.depthBias;
        }
        for (std::size_t unit = 0; unit < state.samplers.size(); ++unit)
        {
            if (boundSamplers_[unit] != state.samplers[unit])
            {
                glBindSampler(static_cast<GLuint>(unit), samplers_[static_cast<std::size_t>(state.samplers[unit])]);
                boundSamplers_[unit] = state.samplers[unit];
            }
        }
    }

    Math::Vec2 Device::PixelCenterOffset(bool lines) const noexcept
    {
        const float offset = lines ? 63.0f / 64.0f : pixelCenter_;
        return {offset / static_cast<float>(viewport_.width), -offset / static_cast<float>(viewport_.height)};
    }
}
