#pragma once

#include <cstdint>

namespace GalaxyEggbert::Render
{
    // What each vertex of a Mesh holds, in this order, one after another. A shader reads each at the
    // same location whatever the layout:
    //
    //   layout(location = 0) in vec3 aPosition;
    //   layout(location = 1) in vec3 aNormal;
    //   layout(location = 2) in vec4 aColor;        // four bytes, 0 to 1 in the shader
    //   layout(location = 3) in vec2 aTexCoord;
    //   layout(location = 4) in vec4 aBoneWeights;
    //   layout(location = 5) in vec4 aBoneIndices;  // four bytes, 0 to 255 in the shader
    enum class VertexLayout : std::uint8_t
    {
        PositionColor,
        PositionTexture,
        PositionColorTexture,
        PositionNormalTexture,
        PositionNormalColorTexture,
        Skinned, // position, normal, texture, bone weights, bone indices: a model's part
    };

    [[nodiscard]] constexpr bool HasNormals(VertexLayout layout) noexcept
    {
        return layout == VertexLayout::PositionNormalTexture || layout == VertexLayout::PositionNormalColorTexture ||
               layout == VertexLayout::Skinned;
    }

    [[nodiscard]] constexpr bool HasColors(VertexLayout layout) noexcept
    {
        return layout == VertexLayout::PositionColor || layout == VertexLayout::PositionColorTexture ||
               layout == VertexLayout::PositionNormalColorTexture;
    }

    [[nodiscard]] constexpr bool HasTexCoords(VertexLayout layout) noexcept
    {
        return layout != VertexLayout::PositionColor;
    }

    // Bytes a vertex.
    [[nodiscard]] constexpr int StrideOf(VertexLayout layout) noexcept
    {
        return 12 + (HasNormals(layout) ? 12 : 0) + (HasColors(layout) ? 4 : 0) + (HasTexCoords(layout) ? 8 : 0) +
               (layout == VertexLayout::Skinned ? 20 : 0);
    }
}
