#include <GalaxyEggbert/Game/PostProcess.hpp>

#include <GalaxyEggbert/Math/Color.hpp>
#include <GalaxyEggbert/Render/Device.hpp>
#include <GalaxyEggbert/Render/ScreenLayout.hpp>
#include <GalaxyEggbert/Render/ScreenPass.hpp>
#include <GalaxyEggbert/Render/Shader.hpp>
#include <GalaxyEggbert/Render/Texture.hpp>

#include <iostream>

namespace GalaxyEggbert::Game
{
    namespace
    {

        // Render::DrawScreenPass's vertices; the quad's corners map the source whole.
        const char* const kPostVertexSource = R"(
layout(location = 0) in vec3 aPos;
layout(location = 3) in vec2 aTexCoord;
uniform mat4 Projection;
out vec2 TexCoord;
void main()
{
    gl_Position = Projection * vec4(aPos, 1.0);
    TexCoord = aTexCoord;
}
)";

        // What shines: the bright part of each pixel, a soft knee so the glow fades in.
        const char* const kBrightFragment = R"(
uniform sampler2D uTexture;
in vec2 TexCoord;
out vec4 FragColor;
void main()
{
    vec3 c = texture(uTexture, TexCoord).rgb;
    float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
    float peak = max(c.r, max(c.g, c.b));
    float shine = smoothstep(0.78, 0.98, luma) * smoothstep(0.85, 1.0, peak);
    FragColor = vec4(c * shine, 1.0);
}
)";

        // A nine-tap Gaussian along uStep (one texel across, then one down).
        const char* const kBlurFragment = R"(
uniform sampler2D uTexture;
uniform vec2 uStep;
in vec2 TexCoord;
out vec4 FragColor;
void main()
{
    vec3 sum = texture(uTexture, TexCoord).rgb * 0.227027;
    sum += (texture(uTexture, TexCoord + uStep * 1.3846).rgb + texture(uTexture, TexCoord - uStep * 1.3846).rgb) * 0.3162162;
    sum += (texture(uTexture, TexCoord + uStep * 3.2308).rgb + texture(uTexture, TexCoord - uStep * 3.2308).rgb) * 0.0702703;
    FragColor = vec4(sum, 1.0);
}
)";

        // The picture with its glow laid over it (screen: it brightens without clipping), a touch more
        // colour and the corners a little darker.
        const char* const kCompositeFragment = R"(
uniform sampler2D uTexture;
uniform sampler2D uBloom;
in vec2 TexCoord;
out vec4 FragColor;
void main()
{
    vec3 scene = texture(uTexture, TexCoord).rgb;
    vec3 glow = texture(uBloom, TexCoord).rgb * 0.9;
    vec3 c = 1.0 - (1.0 - scene) * (1.0 - clamp(glow, 0.0, 1.0));
    float grey = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = mix(vec3(grey), c, 1.08);
    vec2 d = TexCoord - 0.5;
    c *= 1.0 - dot(d, d) * 0.32;
    FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)";

        // FXAA (after Timothy Lottes' FXAA 3, the console variant): where the luma steps across an edge,
        // the pixel is blended along the edge's direction, so block edges come out smooth, not stepped.
        const char* const kFxaaFragmentSource = R"(
uniform sampler2D uTexture;
uniform vec2 uTexel;
in vec2 TexCoord;
out vec4 FragColor;
float Luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
void main()
{
    vec3 rgbNW = texture(uTexture, TexCoord + vec2(-1.0, -1.0) * uTexel).rgb;
    vec3 rgbNE = texture(uTexture, TexCoord + vec2(1.0, -1.0) * uTexel).rgb;
    vec3 rgbSW = texture(uTexture, TexCoord + vec2(-1.0, 1.0) * uTexel).rgb;
    vec3 rgbSE = texture(uTexture, TexCoord + vec2(1.0, 1.0) * uTexel).rgb;
    vec3 rgbM = texture(uTexture, TexCoord).rgb;
    float lumaNW = Luma(rgbNW);
    float lumaNE = Luma(rgbNE);
    float lumaSW = Luma(rgbSW);
    float lumaSE = Luma(rgbSE);
    float lumaM = Luma(rgbM);
    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));
    if (lumaMax - lumaMin < max(0.0312, lumaMax * 0.125))
    {
        FragColor = vec4(rgbM, 1.0);
        return;
    }
    vec2 dir = vec2(-((lumaNW + lumaNE) - (lumaSW + lumaSE)), (lumaNW + lumaSW) - (lumaNE + lumaSE));
    float reduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * (0.25 / 8.0), 1.0 / 128.0);
    float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * rcpDirMin, vec2(-8.0), vec2(8.0)) * uTexel;
    vec3 rgbA = 0.5 * (texture(uTexture, TexCoord + dir * (1.0 / 3.0 - 0.5)).rgb +
                       texture(uTexture, TexCoord + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 rgbB = rgbA * 0.5 + 0.25 * (texture(uTexture, TexCoord - dir * 0.5).rgb +
                                     texture(uTexture, TexCoord + dir * 0.5).rgb);
    float lumaB = Luma(rgbB);
    FragColor = vec4((lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB, 1.0);
}
)";
    }

    const char* PostVertexSource() noexcept
    {
        return kPostVertexSource;
    }

    const char* FxaaFragmentSource() noexcept
    {
        return kFxaaFragmentSource;
    }

    bool PostProcess::Prepare(int width, int height)
    {
        if (m_failed)
        {
            return false;
        }
        if (!m_composite)
        {
            m_brightPass = Render::Shader::Compile("the glow's bright pass", kPostVertexSource, kBrightFragment);
            m_blurPass = Render::Shader::Compile("the glow's blur", kPostVertexSource, kBlurFragment);
            m_composite = Render::Shader::Compile("the glow's composite", kPostVertexSource, kCompositeFragment);
            m_fxaa = Render::Shader::Compile("the edge smoothing (FXAA)", kPostVertexSource, kFxaaFragmentSource);
            if (!m_brightPass || !m_blurPass || !m_composite || !m_fxaa)
            {
                m_failed = true;
                return false;
            }
            m_composite->SetInt("uBloom", 1);
        }
        if (width != m_width || height != m_height || !m_scene)
        {
            try
            {
                m_scene.reset();
                m_bright.reset();
                m_blur.reset();
                m_graded.reset();
                m_scene = std::make_unique<Render::RenderTarget>(width, height, Render::ColorFormat::Rgba8,
                                                                 Render::DepthFormat::Depth24Stencil8);
                // The glow at a quarter of the size (a sixteenth of the pixels): blurred anyway.
                const int halfW = std::max(1, width / 4);
                const int halfH = std::max(1, height / 4);
                m_bright = std::make_unique<Render::RenderTarget>(halfW, halfH, Render::ColorFormat::Rgba8,
                                                                 Render::DepthFormat::None);
                m_blur = std::make_unique<Render::RenderTarget>(halfW, halfH, Render::ColorFormat::Rgba8,
                                                                 Render::DepthFormat::None);
                m_graded = std::make_unique<Render::RenderTarget>(width, height, Render::ColorFormat::Rgba8,
                                                                 Render::DepthFormat::None);
                m_width = width;
                m_height = height;
            }
            catch (const std::exception& error)
            {
                std::cout << "GalaxyEggbertCNA: 3D effects: no render targets (" << error.what() << "), no glow." << std::endl;
                m_failed = true;
                return false;
            }
        }
        return true;
    }

    bool PostProcess::Begin(Render::Device& device, const Math::Color& clear, int width, int height)
    {
        if (width <= 0 || height <= 0)
        {
            width = Render::kScreenWidth;
            height = Render::kScreenHeight;
        }
        if (!Prepare(width, height))
        {
            return false;
        }
        device.SetTarget(m_scene.get());
        device.Clear(clear);
        return true;
    }

    void PostProcess::End(Render::Device& device, bool glow)
    {
        using Render::DrawScreenPass;
        constexpr auto kSmooth = Render::Sampler::LinearClamp;

        const Render::RenderTarget* smoothed = m_scene.get();
        if (glow)
        {
            device.SetTarget(m_bright.get());
            DrawScreenPass(device, *m_brightPass, m_scene->Color(), kSmooth);
            m_blurPass->SetVec2("uStep", 1.0f / static_cast<float>(m_bright->Width()), 0.0f);
            device.SetTarget(m_blur.get());
            DrawScreenPass(device, *m_blurPass, m_bright->Color(), kSmooth);
            m_blurPass->SetVec2("uStep", 0.0f, 1.0f / static_cast<float>(m_bright->Height()));
            device.SetTarget(m_bright.get());
            DrawScreenPass(device, *m_blurPass, m_blur->Color(), kSmooth);
            m_composite->SetTexture(device, 1, m_bright->Color());
            device.SetTarget(m_graded.get());
            DrawScreenPass(device, *m_composite, m_scene->Color(), kSmooth);
            smoothed = m_graded.get();
        }
        m_fxaa->SetVec2("uTexel", 1.0f / static_cast<float>(m_width), 1.0f / static_cast<float>(m_height));
        device.SetTarget(nullptr);
        DrawScreenPass(device, *m_fxaa, smoothed->Color(), kSmooth);
    }
}
