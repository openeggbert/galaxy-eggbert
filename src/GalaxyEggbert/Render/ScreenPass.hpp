#pragma once

#include <GalaxyEggbert/Render/Device.hpp>

namespace GalaxyEggbert::Render
{
    class Shader;

    // Draws one picture all over the present target through a shader: a step of the picture's finish.
    // The shader gets the picture as texture unit 0, positions and texture coordinates as in
    // VertexLayout::PositionTexture, and `Projection`. Leaves device.state as it was.
    void DrawScreenPass(Device& device, Shader& shader, const Texture& picture, Sampler sampler, Blend blend = Blend::Opaque);
}
