#pragma once

#include <GalaxyEggbert/Game/TextureScale.hpp>
#include <GalaxyEggbert/Render/Image.hpp>
#include <GalaxyEggbert/Render/Texture.hpp>

#include <string>

namespace GalaxyEggbert::Game
{
    // Loads a sheet into `target`, the 2x one when wanted, and remembers the scale it was loaded at
    // (TextureScale.hpp). `target` must stay where it is: the scale is remembered by its address.
    inline void LoadScaledTexture(Render::Texture& target, const std::string& path)
    {
        int scale = 1;
        target = Render::Texture(Render::LoadPng(ScaledContentPath(path, &scale)));
        SetTextureScale(&target, scale);
    }
}
