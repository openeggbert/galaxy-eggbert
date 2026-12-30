#pragma once

// What the 3D effects' Ultra level lends the world's shaders each frame (the game owns it; see
// UltraLogic.hpp for how each is made): the sky's light, the terrain atlas's surface maps, and the
// screen's occlusion (UltraFinish.hpp's, of this frame's depth and normals).

#include <GalaxyEggbert/Math/Vector.hpp>
#include <GalaxyEggbert/Render/Texture.hpp>

#include <array>

namespace GalaxyEggbert::Game
{
    struct UltraSceneAssets
    {
        // The background picture as the sky's light: its levels, ever softer (reflections, by roughness)...
        const Render::Texture* environment = nullptr;
        int environmentLevels = 1;
        // ...and its irradiance (UltraLogic.hpp SkyEnvironment::irradiance).
        std::array<Math::Vec3, 9> irradiance{};
        // The terrain atlas finer (TerrainMaps.hpp Upscale), for Ultra's terrain; nullptr: as it is.
        const Render::Texture* terrainAlbedo = nullptr;
        // The terrain atlas's surface (roughness, metalness, cavity) and normals, texel for texel with its
        // colours; nullptr: an even surface.
        const Render::Texture* terrainSurface = nullptr;
        const Render::Texture* terrainNormals = nullptr;
        // This frame's screen-space occlusion (r ambient, g the sun's contact shadow) at the scene target's
        // size; nullptr: none.
        const Render::Texture* screenOcclusion = nullptr;
    };
}
