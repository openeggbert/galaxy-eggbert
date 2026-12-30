#include <GalaxyEggbert/Render/ScreenPass.hpp>

#include <GalaxyEggbert/Math/Matrix.hpp>
#include <GalaxyEggbert/Render/Mesh.hpp>
#include <GalaxyEggbert/Render/MeshData.hpp>
#include <GalaxyEggbert/Render/Shader.hpp>

namespace GalaxyEggbert::Render
{
    void DrawScreenPass(Device& device, Shader& shader, const Texture& picture, Sampler sampler, Blend blend)
    {
        const auto width = static_cast<float>(device.Width());
        const auto height = static_cast<float>(device.Height());
        const float top = picture.BottomUp() ? 1.0f : 0.0f;
        const float bottom = 1.0f - top;

        MeshData quad;
        quad.positions = {{0.0f, 0.0f, 0.0f}, {width, 0.0f, 0.0f}, {width, height, 0.0f}, {0.0f, height, 0.0f}};
        quad.texCoords = {{0.0f, top}, {1.0f, top}, {1.0f, bottom}, {0.0f, bottom}};
        quad.indices = {0, 1, 2, 2, 3, 0};

        const DrawState saved = device.state;
        device.state.blend = blend;
        device.state.depth = Depth::Off;
        device.state.cull = Cull::None;
        device.state.depthBias = {};
        device.state.samplers[0] = sampler;
        shader.world = Math::Mat4::Identity();
        shader.view = Math::Mat4::Identity();
        shader.projection = Math::OrthographicOffCenter(0.0f, width, height, 0.0f, 0.0f, -1.0f);
        shader.SetTexture(device, 0, picture);
        Mesh(quad, VertexLayout::PositionTexture).Draw(device, shader);
        device.state = saved;
    }
}
